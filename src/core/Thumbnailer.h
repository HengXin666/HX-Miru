// Async thumbnails in the freedesktop cache: images via libvips, videos via ffmpegthumbnailer, ffmpeg or libmpv
#pragma once

#include "ImagePipeline.h"
#include "ThumbnailPaths.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QThreadPool>

#include <mutex>

namespace mitemite {

class Thumbnailer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int maxConcurrency READ maxConcurrency WRITE setMaxConcurrency NOTIFY maxConcurrencyChanged)

public:
    enum class VideoTool { Auto, FfmpegThumbnailer, Ffmpeg, Mpv };

    explicit Thumbnailer(QObject *parent = nullptr);
    ~Thumbnailer() override;

    int maxConcurrency() const { return m_pool.maxThreadCount(); }
    void setMaxConcurrency(int n);
    void setVideoTool(VideoTool tool) { m_videoTool = tool; }

    // Cached or generated thumbnail at least requested's longer edge (256 when invalid); callback on a worker.
    // The newest burst of requests runs first; urgent ones (the viewer's own preview) before all of them
    TicketPtr request(const QString &path, QSize requested, ImageTicket::Callback cb, bool urgent = false);

    // Blocking variants, used by the workers and by tests
    static QImage loadOrCreate(const QString &path, thumbs::Flavor flavor, VideoTool tool, QString *error);
    static QImage videoFrame(const QString &path, int edge, VideoTool tool, QString *error);
    static VideoTool resolveTool(VideoTool tool);

signals:
    void maxConcurrencyChanged();
    // A thumbnail of path is now in the cache (worker thread; connect queued)
    void thumbnailReady(const QString &path, const QString &thumbPath);

private:
    QThreadPool m_pool;
    std::mutex m_mutex;
    struct Pending
    {
        std::vector<TicketPtr> waiters;
        int priority = 0;
        bool running = false;
    };
    QHash<QString, Pending> m_inflight;
    QElapsedTimer m_burstClock;
    int m_burst = 0;
    VideoTool m_videoTool = VideoTool::Auto;
};

} // namespace mitemite
