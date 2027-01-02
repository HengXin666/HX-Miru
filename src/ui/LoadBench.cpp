#include "LoadBench.h"
#include "Pages.h"

#include "MediaTypes.h"
#include "OpenTrace.h"

#include <QFileInfo>
#include <QQuickItem>
#include <QQuickWindow>

#include <cstdio>

namespace mitemite {
namespace {

constexpr int kPollMs = 10;
constexpr int kPhaseTimeoutMs = 20000;
constexpr int kEnhancedWaitMs = 3000; // after the first frame, how long an enhanced one may take

bool isThumb(const QQuickItem *item)
{
    if (!item->inherits("QQuickImage"))
        return false;
    return item->property("source").toUrl().toString().startsWith(QLatin1String("image://mitemite/thumb/"));
}

// The nearest GridView above item: its on-screen rect is what the user sees of the cells
QQuickItem *gridOf(QQuickItem *item)
{
    for (QQuickItem *p = item->parentItem(); p; p = p->parentItem())
        if (p->inherits("QQuickGridView"))
            return p;
    return nullptr;
}

} // namespace

LoadBench::LoadBench(QQuickWindow *window, const QString &path, const QElapsedTimer &clock, QObject *parent)
    : QObject(parent), m_window(window), m_path(path), m_clock(clock)
{
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &LoadBench::poll);
}

void LoadBench::start()
{
    connect(m_window, SIGNAL(imageShown(QString, QString)), this, SLOT(onShown(QString, QString)));
    if (kindOf(m_path) == MediaKind::Video) {
        trace::enable();
        m_phase = Phase::Video;
        std::printf("load bench: %s\n", qPrintable(m_path));
        m_poll.start();
        return;
    }
    m_phase = QFileInfo(m_path).isDir() ? Phase::Grid : Phase::Viewer;
    m_target = m_phase == Phase::Viewer ? m_path : QString();
    m_phaseStart = 0; // the first phase counts from process start
    std::printf("load bench: %s\n", qPrintable(m_path));
    m_poll.start();
}

void LoadBench::onShown(const QString &path, const QString &layer)
{
    if (m_target.isEmpty() || path != m_target)
        return;
    const qint64 now = m_clock.elapsed() - m_phaseStart;
    if (m_firstAt < 0) {
        m_firstAt = now;
        m_firstLayer = layer;
        std::printf("  first image on screen: %lld ms (%s)\n", static_cast<long long>(now), qPrintable(layer));
    }
    if (layer == QLatin1String("fit") && m_sharpAt < 0) {
        m_sharpAt = now;
        std::printf("  sharp image on screen: %lld ms\n", static_cast<long long>(now));
    }
}

LoadBench::Thumbs LoadBench::countThumbs(QQuickItem *root) const
{
    // Thumbnails inside the pane's grids and on screen within their grid's viewport. The filmstrip's overlay
    // hides itself after 2 s idle, so visibility is not asked: a mouse move would show the cells as they are
    Thumbs t;
    if (isThumb(root)) {
        QQuickItem *grid = gridOf(root);
        if (!grid || grid->width() <= 0 || root->width() <= 0)
            return t;
        const QRectF view = grid->mapRectToScene(QRectF(0, 0, grid->width(), grid->height()));
        const QRectF cell = root->mapRectToScene(QRectF(0, 0, root->width(), root->height()));
        if (view.intersects(cell)) {
            ++t.visible;
            if (root->property("status").toInt() == 1) // Image.Ready
                ++t.ready;
        }
        return t;
    }
    for (QQuickItem *child : root->childItems()) {
        if (!child->isVisible() && root->isVisible() && child->opacity() > 0)
            continue; // hidden on its own, not under the faded overlay
        const Thumbs c = countThumbs(child);
        t.visible += c.visible;
        t.ready += c.ready;
    }
    return t;
}

void LoadBench::pollVideo()
{
    const qint64 now = m_clock.elapsed();
    if (trace::seen("first frame") && m_firstAt < 0)
        m_firstAt = now;
    const bool enhanced = trace::seen("first enhanced frame");
    const bool settled = m_firstAt >= 0 && (enhanced || now - m_firstAt > kEnhancedWaitMs);
    if (!settled && now <= kPhaseTimeoutMs)
        return;
    m_stuck = m_firstAt < 0 ? 1 : 0;
    std::printf("  %s\n", m_firstAt < 0 ? "no frame (stuck)" : enhanced ? "enhanced frame shown" : "no enhanced frame");
    m_phase = Phase::Done;
    m_poll.stop();
    std::fflush(stdout);
    emit finished(m_stuck);
}

void LoadBench::poll()
{
    if (m_phase == Phase::Video) {
        pollVideo();
        return;
    }
    const qint64 now = m_clock.elapsed() - m_phaseStart;
    auto *pane = qobject_cast<QQuickItem *>(pageOf(m_window, m_phase == Phase::Grid ? "grid" : "viewer"));
    const Thumbs t = pane ? countThumbs(pane) : Thumbs{};
    const bool imageDone = m_phase != Phase::Viewer || m_sharpAt >= 0;
    if (t.visible > 0 && t.ready == t.visible && imageDone)
        finishPhase(false, t);
    else if (now > kPhaseTimeoutMs)
        finishPhase(true, t);
}

void LoadBench::finishPhase(bool timedOut, const Thumbs &t)
{
    const qint64 now = m_clock.elapsed() - m_phaseStart;
    const char *where = m_phase == Phase::Grid ? "grid" : "filmstrip";
    if (timedOut) {
        std::printf("  %s: only %d of %d visible thumbnails after %lld ms (stuck)\n", where, t.ready, t.visible,
                    static_cast<long long>(now));
        m_stuck += t.visible - t.ready;
    } else {
        std::printf("  %s: all %d visible thumbnails at %lld ms\n", where, t.visible, static_cast<long long>(now));
    }
    if (m_phase == Phase::Grid) {
        openFirstImage();
        return;
    }
    m_phase = Phase::Done;
    m_poll.stop();
    std::fflush(stdout);
    emit finished(m_stuck);
}

void LoadBench::openFirstImage()
{
    // the window's DirModel as the pages get it (the viewer page may not be made yet)
    QObject *grid = pageOf(m_window, "grid");
    QObject *dirModel = grid ? grid->property("dirModel").value<QObject *>() : nullptr;
    QString first;
    if (dirModel) {
        int row = -1;
        QMetaObject::invokeMethod(dirModel, "stepFrom", Q_RETURN_ARG(int, row), Q_ARG(int, -1), Q_ARG(int, 1),
                                  Q_ARG(bool, true));
        QMetaObject::invokeMethod(dirModel, "pathAt", Q_RETURN_ARG(QString, first), Q_ARG(int, row));
    }
    if (first.isEmpty()) {
        std::printf("  no image in the folder; filmstrip not measured\n");
        m_phase = Phase::Done;
        m_poll.stop();
        emit finished(m_stuck);
        return;
    }
    m_phase = Phase::Viewer;
    m_phaseStart = m_clock.elapsed();
    m_target = first;
    m_firstAt = m_sharpAt = -1;
    std::printf("  open %s from the grid\n", qPrintable(QFileInfo(first).fileName()));
    QMetaObject::invokeMethod(m_window, "open", Q_ARG(QVariant, first));
}

} // namespace mitemite
