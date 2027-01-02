// Page-switch benchmark (hx-mitemite --bench-pages DIR): the gallery's --bench-switch on this window. It keeps the
// window rendering every frame, then every 1000 ms switches the main page (看图, 网格, 最近播放, 番剧, 设置) as the
// title-bar buttons do, through --bench-steps rounds, and prints per switch: the first frame interval after the
// call (the stall the click causes), the longest frame interval and the frames over 20 ms in the 800 ms after it,
// and when the page was shown and settled (with the PageHost: its currentKey and !transitioning). Round 1 creates
// the pages, later rounds find them made. DIR: a folder with images (scripts/shot-data.sh's photos/)
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>

#include <vector>

class QQuickWindow;

namespace mitemite {

class PageBench : public QObject
{
    Q_OBJECT

public:
    PageBench(QQuickWindow *window, const QString &dir, int rounds, QObject *parent = nullptr);
    void start();

signals:
    void finished();

private:
    struct Switch
    {
        QString key;
        int round = 0;
        double first = -1; // ms from the call to the next frame
        double worst = 0; // longest frame interval in the window
        int slow = 0; // frames over 20 ms
        double shown = -1; // ms until the page is the current one and no longer moving
    };

    void next();
    void call(const QString &key);
    void close();
    void report();
    bool settled(const QString &key) const;

    QQuickWindow *m_window;
    QString m_image;
    int m_rounds;
    QStringList m_order;
    int m_step = 0;
    QElapsedTimer m_clock;
    qint64 m_last = 0;
    qint64 m_callAt = 0;
    bool m_measuring = false;
    Switch m_cur;
    std::vector<Switch> m_log;
};

} // namespace mitemite
