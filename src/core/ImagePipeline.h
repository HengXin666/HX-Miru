// Screen-size image decoding with prefetch, a byte-bounded LRU and zoom tiles; feeds the "mitemite" image provider
#pragma once

#include "ByteLruCache.h"
#include "ImageDecoder.h"

#include <QHash>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QThreadPool>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <mutex>

namespace mitemite {

class DirModel;

// One waiter on a decode; cancel() makes its callback a no-op
class ImageTicket
{
public:
    using Callback = std::function<void(const QImage &, const QString &error)>;
    explicit ImageTicket(Callback cb) : m_cb(std::move(cb)) {}
    void cancel();
    bool cancelled() const;
    void deliver(const QImage &image, const QString &error);

private:
    mutable std::mutex m_mutex;
    Callback m_cb;
    bool m_cancelled = false;
};
using TicketPtr = std::shared_ptr<ImageTicket>;

class ImagePipeline : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QSize targetSize READ targetSize WRITE setTargetSize NOTIFY targetSizeChanged)
    Q_PROPERTY(qint64 cacheLimitBytes READ cacheLimitBytes WRITE setCacheLimitBytes NOTIFY statsChanged)
    Q_PROPERTY(qint64 cacheBytes READ cacheBytes NOTIFY statsChanged)
    Q_PROPERTY(double lastDecodeMs READ lastDecodeMs NOTIFY statsChanged)
    Q_PROPERTY(int tileSize READ tileSize CONSTANT)

public:
    static constexpr qint64 kDefaultCacheBytes = 512LL * 1024 * 1024;
    static constexpr int kTileSize = 512;

    explicit ImagePipeline(QObject *parent = nullptr);
    ~ImagePipeline() override;

    QSize targetSize() const;
    // Window size times devicePixelRatio; prefetch decodes at this size
    void setTargetSize(const QSize &size);
    qint64 cacheLimitBytes() const;
    void setCacheLimitBytes(qint64 bytes);
    qint64 cacheBytes() const;
    double lastDecodeMs() const;
    int tileSize() const { return kTileSize; }

    // Fit-to-target image; callback runs on a worker thread, or right away when cached. Invalid target means targetSize
    TicketPtr requestFit(const QString &path, QSize target, ImageTicket::Callback cb);
    // One kTileSize tile of the level's pixels (level n = native / 2^n)
    TicketPtr requestTile(const QString &path, int level, int tx, int ty, ImageTicket::Callback cb);
    // Cached fit image covering target, or a null image
    QImage cachedFit(const QString &path, QSize target = {});

    // paths[0] is shown now, then next, prev, next+2, prev-2; stale queued prefetches are dropped
    Q_INVOKABLE void setFocus(const QStringList &paths);
    // setFocus from a DirModel row, images only
    Q_INVOKABLE void prefetchAround(mitemite::DirModel *model, int row);
    Q_INVOKABLE bool isAnimated(const QString &path);
    Q_INVOKABLE QSize sourceSize(const QString &path);
    // Pyramid level whose pixels are at least as dense as zoom (screen px per source px)
    Q_INVOKABLE int levelForZoom(double zoom) const;
    // {width, height, cols, rows, tileSize, scale} of a level
    Q_INVOKABLE QVariantMap levelInfo(const QString &path, int level);
    Q_INVOKABLE QString fitUrl(const QString &path) const;
    Q_INVOKABLE QString tileUrl(const QString &path, int level, int tx, int ty) const;
    Q_INVOKABLE QString thumbUrl(const QString &path) const;
    // The same thumbnail for the image being viewed: generated ahead of every grid's queue
    Q_INVOKABLE QString previewUrl(const QString &path) const;
    // Seek-bar hover preview of a video: the keyframe at or before seconds, width px wide (served by SeekPreview)
    Q_INVOKABLE QString frameUrl(const QString &path, double seconds, int width = 160) const;
    // image://mitemite/exif/<id>: the embedded EXIF thumbnail, an error when the file has none
    Q_INVOKABLE QString exifUrl(const QString &path) const;
    // JPEG with an embedded EXIF thumbnail (header read, remembered per path)
    Q_INVOKABLE bool hasExifThumbnail(const QString &path);
    // A fit image for targetSize is cached, so fitUrl(path) shows at once
    Q_INVOKABLE bool hasFit(const QString &path) { return !cachedFit(path).isNull(); }
    // Header-only {width, height, format, camera, lens, exposure, aperture, iso, focal, taken, software}
    Q_INVOKABLE QVariantMap metadata(const QString &path) const;
    Q_INVOKABLE void clearCache();

    // Blocks until no decode is queued or running; for tests and the bench
    bool waitIdle(int msecs = 30000);
    quint64 generation() const;
    int pendingJobs() const;

signals:
    void targetSizeChanged();
    void statsChanged();
    // Emitted from a worker thread; connect queued
    void decoded(const QString &path, double ms, bool prefetch);

private:
    struct Job;
    using JobPtr = std::shared_ptr<Job>;
    struct FitEntry
    {
        QImage image;
        QSize decodedFor;
        bool full = false;
    };

    static bool covers(const FitEntry &e, const QSize &target);
    QSize effectiveTarget(QSize target) const;
    JobPtr enqueueLocked(const QString &key, std::function<void(Job &)> work, int priority, bool prefetch);
    void runJob(const JobPtr &job);
    void finishJob(const JobPtr &job, const QImage &image, const QString &error);
    void dropStaleLocked(const QSet<QString> &wanted);
    void runFit(Job &job, const QString &path, QSize target);

    QThreadPool m_pool;
    mutable std::mutex m_mutex;
    ByteLruCache<QString, FitEntry> m_fit;
    ByteLruCache<QString, QImage> m_tiles;
    QHash<QString, JobPtr> m_jobs;
    QHash<QString, ProbeInfo> m_probes;
    QHash<QString, bool> m_exifThumbs;
    QSize m_target{1920, 1080};
    qint64 m_limit = kDefaultCacheBytes;
    double m_lastMs = 0;
    quint64 m_generation = 0;
};

} // namespace mitemite
