// Key-hold benchmark: steps → as an auto-repeating key does, every interval, and records, per image, when its
// first pixels (EXIF or freedesktop thumbnail, or a cached fit) and its sharp fit image reached the screen
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>

class QQuickWindow;

namespace mitemite {

class SwitchBench : public QObject
{
    Q_OBJECT

public:
    SwitchBench(QQuickWindow *window, int steps, int intervalMs, QObject *parent = nullptr);
    void start();

signals:
    void finished();

private slots:
    void onShown(const QString &path, const QString &layer);

private:
    struct Step
    {
        QString path;
        qint64 pressedAt = -1;
        qint64 firstAt = -1; // first layer for this path on screen
        QString firstLayer;
        qint64 sharpAt = -1; // fit layer on screen
    };

    void press(bool repeat);
    void release();
    void report();

    QQuickWindow *m_window;
    int m_steps;
    int m_intervalMs;
    int m_done = 0;
    QElapsedTimer m_clock;
    QList<Step> m_log;
    QHash<QString, qsizetype> m_lastStepOf;
};

} // namespace mitemite
