#include "Thumbnailer.h"

#include "DirScan.h"
#include "ImageDecoder.h"
#include "MediaTypes.h"
#include "MpvFrameGrab.h"

#include <QFileInfo>
#include <QMimeDatabase>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <limits>

namespace mitemite {
namespace {

constexpr int kProcessTimeoutMs = 20000;
constexpr int kBurstGapMs = 100; // requests closer than this are one panel filling in

bool runTool(const QString &program, const QStringList &args, QByteArray *out, QString *error)
{
    QProcess proc;
    proc.setProcessChannelMode(QProcess::SeparateChannels);
    proc.start(program, args, QIODevice::ReadOnly);
    if (!proc.waitForStarted(kProcessTimeoutMs) || !proc.waitForFinished(kProcessTimeoutMs)) {
        proc.kill();
        proc.waitForFinished(1000);
        *error = program + QStringLiteral(" timed out");
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        *error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        return false;
    }
    if (out)
        *out = proc.readAllStandardOutput();
    return true;
}

QImage viaFfmpegThumbnailer(const QString &path, int edge, QString *error)
{
    QTemporaryDir tmp;
    const QString out = tmp.filePath(QStringLiteral("t.png"));
    const QStringList args{QStringLiteral("-i"), path,
                           QStringLiteral("-o"), out,
                           QStringLiteral("-s"), QString::number(edge),
                           QStringLiteral("-t"), QStringLiteral("10%"),
                           QStringLiteral("-c"), QStringLiteral("png")};
    if (!runTool(QStringLiteral("ffmpegthumbnailer"), args, nullptr, error))
        return {};
    return QImage(out);
}

QImage viaFfmpeg(const QString &path, int edge, QString *error)
{
    QByteArray duration;
    const QStringList probe{QStringLiteral("-v"),
                            QStringLiteral("error"),
                            QStringLiteral("-show_entries"),
                            QStringLiteral("format=duration"),
                            QStringLiteral("-of"),
                            QStringLiteral("csv=p=0"),
                            path};
    double seconds = 0;
    if (runTool(QStringLiteral("ffprobe"), probe, &duration, error))
        seconds = duration.trimmed().toDouble() * 0.1;
    const QString scale = QStringLiteral("scale=%1:%1:force_original_aspect_ratio=decrease").arg(edge);
    const QStringList args{QStringLiteral("-v"),        QStringLiteral("error"),
                           QStringLiteral("-ss"),       QString::number(seconds, 'f', 3),
                           QStringLiteral("-i"),        path,
                           QStringLiteral("-frames:v"), QStringLiteral("1"),
                           QStringLiteral("-vf"),       scale,
                           QStringLiteral("-f"),        QStringLiteral("image2pipe"),
                           QStringLiteral("-vcodec"),   QStringLiteral("png"),
                           QStringLiteral("-")};
    QByteArray png;
    if (!runTool(QStringLiteral("ffmpeg"), args, &png, error))
        return {};
    return QImage::fromData(png, "PNG");
}

QImage scaledToEdge(const QImage &img, int edge)
{
    if (img.isNull() || (img.width() <= edge && img.height() <= edge))
        return img;
    return img.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace

Thumbnailer::Thumbnailer(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(2);
    m_pool.setObjectName(QStringLiteral("mitemite-thumbs"));
}

Thumbnailer::~Thumbnailer()
{
    m_pool.clear();
    m_pool.waitForDone();
}

void Thumbnailer::setMaxConcurrency(int n)
{
    n = std::clamp(n, 1, 16);
    if (n == m_pool.maxThreadCount())
        return;
    m_pool.setMaxThreadCount(n);
    emit maxConcurrencyChanged();
}

Thumbnailer::VideoTool Thumbnailer::resolveTool(VideoTool tool)
{
    if (tool != VideoTool::Auto)
        return tool;
    static const VideoTool found = [] {
        if (!QStandardPaths::findExecutable(QStringLiteral("ffmpegthumbnailer")).isEmpty())
            return VideoTool::FfmpegThumbnailer;
        if (!QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            return VideoTool::Ffmpeg;
        return VideoTool::Mpv;
    }();
    return found;
}

QImage Thumbnailer::videoFrame(const QString &path, int edge, VideoTool tool, QString *error)
{
    switch (resolveTool(tool)) {
    case VideoTool::FfmpegThumbnailer: return viaFfmpegThumbnailer(path, edge, error);
    case VideoTool::Ffmpeg: return viaFfmpeg(path, edge, error);
    default: return scaledToEdge(MpvFrameGrab::grabAtFraction(path, 0.1, error), edge);
    }
}

namespace {

// A folder with no picture to show: a plain folder shape, neutral grey on transparent, so either theme suits it
QImage folderGlyph(int edge)
{
    QImage img(edge, edge * 3 / 4, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const qreal w = img.width(), h = img.height(), r = edge / 32.0;
    const QRectF body(w * 0.28, h * 0.32, w * 0.44, h * 0.42);
    p.setBrush(QColor(138, 143, 152, 200));
    p.drawRoundedRect(QRectF(body.left(), body.top() - h * 0.06, body.width() * 0.42, h * 0.12), r, r);
    p.setBrush(QColor(138, 143, 152, 230));
    p.drawRoundedRect(body, r, r);
    return img;
}

} // namespace

QImage Thumbnailer::loadOrCreate(const QString &path, thumbs::Flavor flavor, VideoTool tool, QString *error)
{
    const int edge = int(flavor);
    // a folder shows its first picture or video, as Dolphin's folder previews do
    if (QFileInfo(path).isDir()) {
        ScanOptions o;
        o.sniffContent = false;
        const QList<DirEntry> entries = scanDirectory(path, o);
        QString ignored;
        const QImage cover = entries.isEmpty() ? QImage() : loadOrCreate(entries.first().path, flavor, tool, &ignored);
        return cover.isNull() ? folderGlyph(edge) : cover;
    }
    // Any fresh flavor at least this big will do, so Dolphin's thumbnails are reused
    for (thumbs::Flavor f :
         {thumbs::Flavor::Normal, thumbs::Flavor::Large, thumbs::Flavor::XLarge, thumbs::Flavor::XXLarge}) {
        if (int(f) < edge)
            continue;
        const QString tp = thumbs::thumbnailPath(path, f);
        if (QFileInfo::exists(tp) && thumbs::isFresh(tp, path))
            return scaledToEdge(QImage(tp), edge);
    }
    if (QFileInfo::exists(thumbs::failPath(path)) && thumbs::isFresh(thumbs::failPath(path), path)) {
        *error = QStringLiteral("thumbnail failed before");
        return {};
    }
    const MediaKind kind = kindOf(path);
    QImage img;
    if (kind == MediaKind::Image)
        img = decoder::decodeFit(path, QSize(edge, edge)).image;
    else if (kind == MediaKind::Video)
        img = videoFrame(path, edge, tool, error);
    if (img.isNull()) {
        if (error->isEmpty())
            *error = QStringLiteral("cannot thumbnail ") + path;
        thumbs::saveFailure(path);
        return {};
    }
    static const QMimeDatabase mimeDb;
    thumbs::save(img, path, flavor, mimeDb.mimeTypeForFile(path, QMimeDatabase::MatchExtension).name());
    return img;
}

TicketPtr Thumbnailer::request(const QString &path, QSize requested, ImageTicket::Callback cb, bool urgent)
{
    auto ticket = std::make_shared<ImageTicket>(std::move(cb));
    const int edge = requested.isValid() ? std::max(requested.width(), requested.height()) : 256;
    const thumbs::Flavor flavor = thumbs::flavorFor(edge);
    const QString key = QString::number(int(flavor)) + u'|' + path;
    int priority = 0;
    {
        std::lock_guard lock(m_mutex);
        // Newest burst first: the panel just shown asks after one that was left; the viewer's own preview first
        if (!m_burstClock.isValid() || m_burstClock.elapsed() > kBurstGapMs)
            ++m_burst;
        m_burstClock.restart();
        priority = urgent ? std::numeric_limits<int>::max() : m_burst;
        auto it = m_inflight.find(key);
        if (it != m_inflight.end()) {
            it->waiters.push_back(ticket);
            if (it->running || priority <= it->priority)
                return ticket;
            it->priority = priority; // queued behind older bursts: queue again at the new priority
        } else {
            m_inflight.insert(key, {{ticket}, priority, false});
        }
    }
    const VideoTool tool = m_videoTool;
    m_pool.start(
        [this, key, path, flavor, tool] {
            {
                std::lock_guard lock(m_mutex);
                auto it = m_inflight.find(key);
                if (it == m_inflight.end() || it->running)
                    return; // done or being done by the same request queued again at a higher priority
                // Scrolled out of view before a worker got to it
                if (std::none_of(it->waiters.begin(), it->waiters.end(), [](const TicketPtr &t) { return !t->cancelled(); })) {
                    m_inflight.erase(it);
                    return;
                }
                it->running = true;
            }
            QString error;
            const QImage img = loadOrCreate(path, flavor, tool, &error);
            std::vector<TicketPtr> waiters;
            {
                std::lock_guard lock(m_mutex);
                waiters = m_inflight.take(key).waiters;
            }
            for (const TicketPtr &t : waiters)
                t->deliver(img, error);
            if (!img.isNull() && !QFileInfo(path).isDir())
                emit thumbnailReady(path, thumbs::thumbnailPath(path, flavor));
        },
        priority);
    return ticket;
}

} // namespace mitemite
