// Frames for a seek bar's hover preview: one private headless libmpv kept open on the file between requests
#pragma once

#include "ImagePipeline.h" // ImageTicket, TicketPtr

#include <QHash>
#include <QImage>
#include <QString>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>

namespace mitemite {

class SeekPreview
{
public:
    SeekPreview();
    ~SeekPreview();
    SeekPreview(const SeekPreview &) = delete;
    SeekPreview &operator=(const SeekPreview &) = delete;

    // The keyframe at or before seconds, scaled to width. Only the newest request is worked on: a request still
    // queued when another arrives is answered with an empty image. Recent frames are cached.
    TicketPtr request(const QString &path, double seconds, int width, ImageTicket::Callback cb);

    // The file is closed after this long without a request (the worker thread then sleeps on a condition)
    static constexpr int kIdleCloseMs = 20000;

private:
    struct Job
    {
        QString path;
        double seconds = 0;
        int width = 160;
        TicketPtr ticket;
    };
    void run();
    static QString key(const QString &path, double seconds, int width);

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::optional<Job> m_job;
    bool m_quit = false;
    QHash<QString, QImage> m_cache;
    std::deque<QString> m_order;
    std::thread m_thread;
};

} // namespace mitemite
