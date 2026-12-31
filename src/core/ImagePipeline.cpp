#include "ImagePipeline.h"

#include "ImageMeta.h"

#include "DirModel.h"
#include "MediaTypes.h"
#include "MiteMiteImageProvider.h"

#include <QRunnable>
#include <QSet>
#include <QThread>

#include <cmath>
#include <condition_variable>

namespace mitemite {
namespace {

std::condition_variable g_idle;
constexpr int kTilePriority = 40;
constexpr int kShownPriority = 30;
constexpr int kNeighbourPriority[] = {kShownPriority, 20, 15, 10, 5};
constexpr qsizetype kMaxProbes = 4096;

qint64 imageCost(const QImage &img)
{
    return img.sizeInBytes() + 256;
}

} // namespace

void ImageTicket::cancel()
{
    std::lock_guard lock(m_mutex);
    m_cancelled = true;
    m_cb = nullptr;
}

bool ImageTicket::cancelled() const
{
    std::lock_guard lock(m_mutex);
    return m_cancelled;
}

void ImageTicket::deliver(const QImage &image, const QString &error)
{
    std::lock_guard lock(m_mutex);
    if (!m_cancelled && m_cb) {
        m_cb(image, error);
        m_cb = nullptr;
    }
}

struct ImagePipeline::Job
{
    QString key;
    QString path;
    QSize target;
    std::function<void(Job &)> work;
    bool prefetch = false;
    quint64 generation = 0;
    std::vector<TicketPtr> waiters;
    QRunnable *runnable = nullptr; // set while queued, cleared when a worker picks it up
    QImage result;
    QString error;

    bool hasLiveWaiter() const
    {
        return std::any_of(waiters.begin(), waiters.end(), [](const TicketPtr &t) { return !t->cancelled(); });
    }
};

ImagePipeline::ImagePipeline(QObject *parent)
    : QObject(parent), m_fit(kDefaultCacheBytes * 3 / 4), m_tiles(kDefaultCacheBytes / 4)
{
    decoder::init();
    // libvips threads each decode itself, so a few jobs at once keep the cores busy without thrashing
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 2, 4));
    m_pool.setObjectName(QStringLiteral("mitemite-decode"));
}

ImagePipeline::~ImagePipeline()
{
    {
        std::lock_guard lock(m_mutex);
        for (const JobPtr &job : std::as_const(m_jobs))
            if (job->runnable && m_pool.tryTake(job->runnable))
                delete std::exchange(job->runnable, nullptr);
    }
    m_pool.waitForDone();
}

QSize ImagePipeline::targetSize() const
{
    std::lock_guard lock(m_mutex);
    return m_target;
}

void ImagePipeline::setTargetSize(const QSize &size)
{
    {
        std::lock_guard lock(m_mutex);
        if (size == m_target || !size.isValid())
            return;
        m_target = size;
    }
    emit targetSizeChanged();
}

qint64 ImagePipeline::cacheLimitBytes() const
{
    std::lock_guard lock(m_mutex);
    return m_limit;
}

void ImagePipeline::setCacheLimitBytes(qint64 bytes)
{
    {
        std::lock_guard lock(m_mutex);
        m_limit = std::max<qint64>(bytes, 16LL * 1024 * 1024);
        m_fit.setMaxBytes(m_limit * 3 / 4);
        m_tiles.setMaxBytes(m_limit / 4);
    }
    emit statsChanged();
}

qint64 ImagePipeline::cacheBytes() const
{
    std::lock_guard lock(m_mutex);
    return m_fit.bytes() + m_tiles.bytes();
}

double ImagePipeline::lastDecodeMs() const
{
    std::lock_guard lock(m_mutex);
    return m_lastMs;
}

quint64 ImagePipeline::generation() const
{
    std::lock_guard lock(m_mutex);
    return m_generation;
}

int ImagePipeline::pendingJobs() const
{
    std::lock_guard lock(m_mutex);
    return int(m_jobs.size());
}

bool ImagePipeline::covers(const FitEntry &e, const QSize &target)
{
    return e.full || (e.decodedFor.width() >= target.width() && e.decodedFor.height() >= target.height());
}

QSize ImagePipeline::effectiveTarget(QSize target) const
{
    return target.isValid() && !target.isEmpty() ? target : m_target;
}

QImage ImagePipeline::cachedFit(const QString &path, QSize target)
{
    std::lock_guard lock(m_mutex);
    target = effectiveTarget(target);
    const FitEntry *e = m_fit.find(path);
    return e && covers(*e, target) ? e->image : QImage();
}

ImagePipeline::JobPtr ImagePipeline::enqueueLocked(const QString &key, std::function<void(Job &)> work, int priority,
                                                   bool prefetch)
{
    auto job = std::make_shared<Job>();
    job->key = key;
    job->work = std::move(work);
    job->prefetch = prefetch;
    job->generation = m_generation;
    job->runnable = QRunnable::create([this, job] { runJob(job); });
    m_jobs.insert(key, job);
    m_pool.start(job->runnable, priority);
    return job;
}

TicketPtr ImagePipeline::requestFit(const QString &path, QSize target, ImageTicket::Callback cb)
{
    auto ticket = std::make_shared<ImageTicket>(std::move(cb));
    std::unique_lock lock(m_mutex);
    target = effectiveTarget(target);
    if (const FitEntry *e = m_fit.find(path); e && covers(*e, target)) {
        const QImage img = e->image;
        lock.unlock();
        ticket->deliver(img, {});
        return ticket;
    }
    QString key = QStringLiteral("f|") + path;
    JobPtr job = m_jobs.value(key);
    if (job && (job->target.width() < target.width() || job->target.height() < target.height())) {
        key += QStringLiteral("|%1x%2").arg(target.width()).arg(target.height());
        job = m_jobs.value(key);
    }
    if (!job) {
        job = enqueueLocked(key, [this, path, target](Job &j) { runFit(j, path, target); }, kShownPriority, false);
        job->path = path;
        job->target = target;
    } else if (job->prefetch && job->runnable && m_pool.tryTake(job->runnable)) {
        // Now on screen: move the queued prefetch to the front
        m_pool.start(job->runnable, kShownPriority);
    }
    job->prefetch = false;
    job->waiters.push_back(ticket);
    return ticket;
}

TicketPtr ImagePipeline::requestTile(const QString &path, int level, int tx, int ty, ImageTicket::Callback cb)
{
    auto ticket = std::make_shared<ImageTicket>(std::move(cb));
    const QString key = QStringLiteral("t|%1|%2|%3|").arg(level).arg(tx).arg(ty) + path;
    std::unique_lock lock(m_mutex);
    if (const QImage *img = m_tiles.find(key)) {
        const QImage copy = *img;
        lock.unlock();
        ticket->deliver(copy, {});
        return ticket;
    }
    JobPtr job = m_jobs.value(key);
    if (!job) {
        job = enqueueLocked(
            key,
            [this, path, level, tx, ty](Job &j) {
                const QRect rect(tx * kTileSize, ty * kTileSize, kTileSize, kTileSize);
                j.result = decoder::decodeRegion(path, level, rect, &j.error);
                if (!j.result.isNull()) {
                    std::lock_guard l(m_mutex);
                    m_tiles.insert(j.key, j.result, imageCost(j.result));
                }
            },
            kTilePriority, false);
        job->path = path;
    }
    job->waiters.push_back(ticket);
    return ticket;
}

void ImagePipeline::runFit(Job &job, const QString &path, QSize target)
{
    DecodeResult r = decoder::decodeFit(path, target);
    job.error = r.error;
    job.result = r.image;
    if (!r.image.isNull()) {
        std::lock_guard lock(m_mutex);
        m_lastMs = r.ms;
        const FitEntry *old = m_fit.peek(path);
        if (!old || !covers(*old, target))
            m_fit.insert(path, FitEntry{r.image, target, r.full}, imageCost(r.image));
        if (m_probes.size() > kMaxProbes)
            m_probes.clear();
        m_probes.insert(path, ProbeInfo{r.sourceSize, r.animated ? 2 : 1, true});
    }
    emit decoded(path, r.ms, job.prefetch);
    emit statsChanged();
}

void ImagePipeline::runJob(const JobPtr &job)
{
    {
        std::lock_guard lock(m_mutex);
        job->runnable = nullptr;
        // Skipped past: nobody waits and it no longer belongs to the current focus
        if (!job->hasLiveWaiter() && (!job->prefetch || job->generation != m_generation)) {
            m_jobs.remove(job->key);
            g_idle.notify_all();
            return;
        }
    }
    job->work(*job);
    finishJob(job, job->result, job->error);
}

void ImagePipeline::finishJob(const JobPtr &job, const QImage &image, const QString &error)
{
    std::vector<TicketPtr> waiters;
    {
        std::lock_guard lock(m_mutex);
        if (m_jobs.value(job->key) == job)
            m_jobs.remove(job->key);
        waiters.swap(job->waiters);
    }
    for (const TicketPtr &t : waiters)
        t->deliver(image, image.isNull() && error.isEmpty() ? QStringLiteral("decode failed") : error);
    g_idle.notify_all();
}

void ImagePipeline::dropStaleLocked(const QSet<QString> &wanted)
{
    for (auto it = m_jobs.begin(); it != m_jobs.end();) {
        Job &job = *it.value();
        if (job.prefetch && !job.hasLiveWaiter() && !wanted.contains(job.path) && job.runnable &&
            m_pool.tryTake(job.runnable)) {
            delete std::exchange(job.runnable, nullptr);
            it = m_jobs.erase(it);
        } else {
            ++it;
        }
    }
}

void ImagePipeline::setFocus(const QStringList &paths)
{
    std::lock_guard lock(m_mutex);
    ++m_generation;
    const QSet<QString> wanted(paths.begin(), paths.end());
    dropStaleLocked(wanted);
    const QSize target = m_target;
    const int n = int(std::min<qsizetype>(paths.size(), std::size(kNeighbourPriority)));
    for (int i = 0; i < n; ++i) {
        const QString &path = paths.at(i);
        if (path.isEmpty())
            continue;
        if (const FitEntry *e = m_fit.peek(path); e && covers(*e, target))
            continue;
        const QString key = QStringLiteral("f|") + path;
        if (JobPtr job = m_jobs.value(key)) {
            job->generation = m_generation;
            continue;
        }
        JobPtr job =
            enqueueLocked(key, [this, path, target](Job &j) { runFit(j, path, target); }, kNeighbourPriority[i], true);
        job->path = path;
        job->target = target;
    }
}

void ImagePipeline::prefetchAround(DirModel *model, int row)
{
    if (!model)
        return;
    QStringList paths;
    paths << (model->isVideoAt(row) ? QString() : model->pathAt(row));
    for (int step : {1, -1, 2, -2})
        paths << model->pathAt(model->stepFrom(row, step, true));
    setFocus(paths);
}

bool ImagePipeline::isAnimated(const QString &path)
{
    if (!mayBeAnimated(path))
        return false;
    sourceSize(path);
    std::lock_guard lock(m_mutex);
    return m_probes.value(path).pages > 1;
}

QSize ImagePipeline::sourceSize(const QString &path)
{
    {
        std::lock_guard lock(m_mutex);
        auto it = m_probes.constFind(path);
        if (it != m_probes.constEnd())
            return it->size;
    }
    const ProbeInfo info = decoder::probe(path);
    std::lock_guard lock(m_mutex);
    if (m_probes.size() > kMaxProbes)
        m_probes.clear();
    m_probes.insert(path, info);
    return info.size;
}

int ImagePipeline::levelForZoom(double zoom) const
{
    if (!(zoom > 0) || zoom >= 1.0)
        return 0;
    return std::clamp(int(std::floor(std::log2(1.0 / zoom))), 0, 8);
}

QVariantMap ImagePipeline::levelInfo(const QString &path, int level)
{
    const QSize src = sourceSize(path);
    if (!src.isValid())
        return {};
    const QSize ls = decoder::levelSize(src, level);
    return {{QStringLiteral("width"), ls.width()},
            {QStringLiteral("height"), ls.height()},
            {QStringLiteral("cols"), (ls.width() + kTileSize - 1) / kTileSize},
            {QStringLiteral("rows"), (ls.height() + kTileSize - 1) / kTileSize},
            {QStringLiteral("tileSize"), kTileSize},
            {QStringLiteral("scale"), 1.0 / double(1 << level)}};
}

QString ImagePipeline::fitUrl(const QString &path) const
{
    return QStringLiteral("image://mitemite/fit/") + encodePathId(path);
}

QString ImagePipeline::tileUrl(const QString &path, int level, int tx, int ty) const
{
    return QStringLiteral("image://mitemite/tile/%1/%2/%3/").arg(level).arg(tx).arg(ty) + encodePathId(path);
}

QString ImagePipeline::thumbUrl(const QString &path) const
{
    return QStringLiteral("image://mitemite/thumb/") + encodePathId(path);
}

QString ImagePipeline::previewUrl(const QString &path) const
{
    return QStringLiteral("image://mitemite/preview/") + encodePathId(path);
}

QString ImagePipeline::frameUrl(const QString &path, double seconds, int width) const
{
    return QStringLiteral("image://mitemite/frame/") + QString::number(qRound64(std::max(0.0, seconds) * 1000)) + u'/' +
           QString::number(width) + u'/' + encodePathId(path);
}

QString ImagePipeline::exifUrl(const QString &path) const
{
    return QStringLiteral("image://mitemite/exif/") + encodePathId(path);
}

bool ImagePipeline::hasExifThumbnail(const QString &path)
{
    const QString suffix = path.section(u'.', -1).toLower();
    if (suffix != u"jpg" && suffix != u"jpeg" && suffix != u"jpe")
        return false;
    {
        std::lock_guard lock(m_mutex);
        const auto it = m_exifThumbs.constFind(path);
        if (it != m_exifThumbs.constEnd())
            return *it;
    }
    const bool has = decoder::hasExifThumbnail(path);
    std::lock_guard lock(m_mutex);
    if (m_exifThumbs.size() > kMaxProbes)
        m_exifThumbs.clear();
    m_exifThumbs.insert(path, has);
    return has;
}

QVariantMap ImagePipeline::metadata(const QString &path) const
{
    return decoder::metadata(path);
}

void ImagePipeline::clearCache()
{
    {
        std::lock_guard lock(m_mutex);
        m_fit.clear();
        m_tiles.clear();
        m_probes.clear();
        m_exifThumbs.clear();
    }
    decoder::releaseRegionSources();
    emit statsChanged();
}

bool ImagePipeline::waitIdle(int msecs)
{
    std::unique_lock lock(m_mutex);
    return g_idle.wait_for(lock, std::chrono::milliseconds(msecs), [this] { return m_jobs.isEmpty(); });
}

} // namespace mitemite
