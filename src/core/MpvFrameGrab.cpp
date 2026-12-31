#include "MpvFrameGrab.h"

#include "MpvNode.h"

#include <QElapsedTimer>
#include <QFile>

#include <mpv/client.h>

#include <clocale>
#include <memory>

namespace mitemite::MpvFrameGrab {
namespace {

using Handle = std::unique_ptr<mpv_handle, decltype(&mpv_terminate_destroy)>;

Handle makeHandle(const QString &start)
{
    std::setlocale(LC_NUMERIC, "C");
    Handle h(mpv_create(), &mpv_terminate_destroy);
    if (!h)
        return h;
    // Paused at the start position, no audio or subtitles, nothing from the user's config
    for (const auto &[k, v] :
         {std::pair{"config", "no"}, std::pair{"vo", "null"}, std::pair{"ao", "null"}, std::pair{"aid", "no"},
          std::pair{"sid", "no"}, std::pair{"pause", "yes"}, std::pair{"hr-seek", "yes"}, std::pair{"hwdec", "no"},
          std::pair{"load-scripts", "no"}, std::pair{"ytdl", "no"}})
        mpv_set_option_string(h.get(), k, v);
    mpv_set_option_string(h.get(), "start", start.toUtf8().constData());
    if (mpv_initialize(h.get()) < 0)
        h.reset();
    return h;
}

// Waits on mpv's own event queue until the frame at the start position is decoded
bool waitForFrame(mpv_handle *h, int timeoutMs, QString *error)
{
    QElapsedTimer timer;
    timer.start();
    bool loaded = false;
    while (timer.elapsed() < timeoutMs) {
        const double left = double(timeoutMs - timer.elapsed()) / 1000.0;
        const mpv_event *ev = mpv_wait_event(h, std::max(0.01, left));
        switch (ev->event_id) {
        case MPV_EVENT_FILE_LOADED: loaded = true; break;
        case MPV_EVENT_PLAYBACK_RESTART:
            if (loaded)
                return true;
            break;
        case MPV_EVENT_END_FILE:
        case MPV_EVENT_SHUTDOWN:
            if (error)
                *error = QStringLiteral("mpv could not open the file");
            return false;
        default: break;
        }
    }
    if (error)
        *error = QStringLiteral("mpv frame grab timed out");
    return false;
}

QImage grab(const QString &path, const QString &start, QString *error, int timeoutMs)
{
    Handle h = makeHandle(start);
    if (!h) {
        if (error)
            *error = QStringLiteral("mpv init failed");
        return {};
    }
    const QByteArray file = QFile::encodeName(path);
    const char *load[] = {"loadfile", file.constData(), nullptr};
    if (mpv_command(h.get(), load) < 0 || !waitForFrame(h.get(), timeoutMs, error))
        return {};
    const char *shot[] = {"screenshot-raw", "video", nullptr};
    NodeGuard result;
    if (mpv_command_ret(h.get(), shot, &result.node) < 0) {
        if (error)
            *error = QStringLiteral("mpv screenshot failed");
        return {};
    }
    return screenshotNodeToImage(&result.node);
}

} // namespace

QImage grabAt(const QString &path, double seconds, QString *error, int timeoutMs)
{
    return grab(path, QString::number(std::max(0.0, seconds), 'f', 3), error, timeoutMs);
}

QImage grabAtFraction(const QString &path, double fraction, QString *error, int timeoutMs)
{
    return grab(path, QString::number(std::clamp(fraction, 0.0, 1.0) * 100.0, 'f', 1) + u'%', error, timeoutMs);
}

} // namespace mitemite::MpvFrameGrab
