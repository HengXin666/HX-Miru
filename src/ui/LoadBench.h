// Cold-load benchmark: from process start, when the first image reached the screen (and its sharp fit), and
// when every thumbnail visible in the grid or the filmstrip had its picture. A directory is measured as the
// grid first, then its first image is opened as from a double click, which measures the filmstrip. A video prints
// the open trace (OpenTrace.h) up to its first frame and, with 画质增强 on, its first enhanced frame
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class QQuickWindow;
class QQuickItem;

namespace mitemite {

class LoadBench : public QObject
{
    Q_OBJECT

public:
    // clock: started at process start, so the numbers include engine and QML load
    LoadBench(QQuickWindow *window, const QString &path, const QElapsedTimer &clock, QObject *parent = nullptr);
    void start();

signals:
    void finished(int stuck);

private slots:
    void onShown(const QString &path, const QString &layer);

private:
    struct Thumbs
    {
        int visible = 0;
        int ready = 0;
    };
    enum class Phase { Grid, Viewer, Video, Done };

    Thumbs countThumbs(QQuickItem *root) const;
    void poll();
    void pollVideo();
    void openFirstImage();
    void finishPhase(bool timedOut, const Thumbs &t);

    QQuickWindow *m_window;
    QString m_path;
    QElapsedTimer m_clock;
    QTimer m_poll;
    Phase m_phase = Phase::Viewer;
    qint64 m_phaseStart = 0;
    qint64 m_firstAt = -1;
    qint64 m_sharpAt = -1;
    QString m_firstLayer;
    QString m_target;
    int m_stuck = 0;
};

} // namespace mitemite
