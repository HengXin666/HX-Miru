#include "SeekPreview.h"

#include "MpvNode.h"

#include <QElapsedTimer>
#include <QFile>

#include <mpv/client.h>

#include <clocale>
#include <memory>

namespace mitemite {
namespace {

constexpr int kCacheFrames = 96;
constexpr double kWaitSeconds = 4.0;

using Handle = std::unique_ptr<mpv_handle, decltype(&mpv_terminate_destroy)>;

// Waits for the next PLAYBACK_RESTART (a seek or the first frame landed); false on error, end or timeout
bool waitRestart(mpv_handle *h, bool needLoad)
{
    QElapsedTimer t;
    t.start();
    bool loaded = !needLoad;
    while (t.elapsed() < kWaitSeconds * 1000) {
        const mpv_event *ev = mpv_wait_event(h, kWaitSeconds - t.elapsed() / 1000.0);
        switch (ev->event_id) {
        case MPV_EVENT_FILE_LOADED: loaded = true; break;
        case MPV_EVENT_PLAYBACK_RESTART:
            if (loaded)
                return true;
            break;
        case MPV_EVENT_END_FILE:
        case MPV_EVENT_SHUTDOWN: return false;
        default: break;
        }
    }
    return false;
}

Handle open(const QString &path)
{
    std::setlocale(LC_NUMERIC, "C");
    Handle h(mpv_create(), &mpv_terminate_destroy);
    if (!h)
        return h;
    // Paused, no audio or subtitles, no user config; keyframe seeks and a cheap decoder: it is a thumbnail
    for (const auto &[k, v] :
         {std::pair{"config", "no"}, std::pair{"vo", "null"}, std::pair{"ao", "null"}, std::pair{"aid", "no"},
          std::pair{"sid", "no"}, std::pair{"pause", "yes"}, std::pair{"hr-seek", "no"}, std::pair{"hwdec", "no"},
          std::pair{"vd-lavc-skiploopfilter", "all"}, std::pair{"vd-lavc-fast", "yes"}, std::pair{"load-scripts", "no"},
          std::pair{"ytdl", "no"}, std::pair{"cache", "no"}, std::pair{"keep-open", "yes"}})
        mpv_set_option_string(h.get(), k, v);
    if (mpv_initialize(h.get()) < 0)
        return Handle(nullptr, &mpv_terminate_destroy);
    const QByteArray file = QFile::encodeName(path);
    const char *load[] = {"loadfile", file.constData(), nullptr};
    if (mpv_command(h.get(), load) < 0 || !waitRestart(h.get(), true))
        return Handle(nullptr, &mpv_terminate_destroy);
    return h;
}

QImage grab(mpv_handle *h, double seconds, int width)
{
    const QByteArray at = QByteArray::number(std::max(0.0, seconds), 'f', 3);
    const char *seek[] = {"seek", at.constData(), "absolute+keyframes", nullptr};
    if (mpv_command(h, seek) < 0 || !waitRestart(h, false))
        return {};
    const char *shot[] = {"screenshot-raw", "video", nullptr};
    NodeGuard result;
    if (mpv_command_ret(h, shot, &result.node) < 0)
        return {};
    const QImage img = screenshotNodeToImage(&result.node);
    return img.isNull() ? img : img.scaledToWidth(width, Qt::SmoothTransformation);
}

} // namespace

SeekPreview::SeekPreview() : m_thread([this] { run(); }) {}

SeekPreview::~SeekPreview()
{
    {
        std::lock_guard lock(m_mutex);
        m_quit = true;
    }
    m_cv.notify_all();
    m_thread.join();
}

QString SeekPreview::key(const QString &path, double seconds, int width)
{
    return QString::number(qRound64(seconds * 10)) + u'|' + QString::number(width) + u'|' + path;
}

TicketPtr SeekPreview::request(const QString &path, double seconds, int width, ImageTicket::Callback cb)
{
    auto ticket = std::make_shared<ImageTicket>(std::move(cb));
    width = std::clamp(width, 32, 640);
    TicketPtr dropped;
    {
        std::lock_guard lock(m_mutex);
        const auto hit = m_cache.constFind(key(path, seconds, width));
        if (hit != m_cache.constEnd()) {
            const QImage img = *hit;
            ticket->deliver(img, {});
            return ticket;
        }
        if (m_job)
            dropped = m_job->ticket;
        m_job = Job{path, seconds, width, ticket};
    }
    if (dropped)
        dropped->deliver({}, QStringLiteral("superseded"));
    m_cv.notify_one();
    return ticket;
}

void SeekPreview::run()
{
    Handle h(nullptr, &mpv_terminate_destroy);
    QString openPath;
    while (true) {
        Job job;
        {
            std::unique_lock lock(m_mutex);
            const bool woke = m_cv.wait_for(lock, std::chrono::milliseconds(kIdleCloseMs), [this] { return m_quit || m_job; });
            if (m_quit)
                return;
            if (!woke) { // idle: let the decoder and the file go
                lock.unlock();
                h.reset();
                openPath.clear();
                continue;
            }
            job = std::move(*m_job);
            m_job.reset();
        }
        if (job.ticket->cancelled())
            continue;
        if (!h || openPath != job.path) {
            h = open(job.path);
            openPath = h ? job.path : QString();
        }
        const QImage img = h ? grab(h.get(), job.seconds, job.width) : QImage();
        if (!img.isNull()) {
            std::lock_guard lock(m_mutex);
            const QString k = key(job.path, job.seconds, job.width);
            if (!m_cache.contains(k)) {
                m_cache.insert(k, img);
                m_order.push_back(k);
                if (m_order.size() > size_t(kCacheFrames)) {
                    m_cache.remove(m_order.front());
                    m_order.pop_front();
                }
            }
        } else if (h) {
            h.reset(); // a failed seek may leave the instance stuck; reopen next time
            openPath.clear();
        }
        job.ticket->deliver(img, img.isNull() ? QStringLiteral("no preview frame") : QString());
    }
}

} // namespace mitemite
