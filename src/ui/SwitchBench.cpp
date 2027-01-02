#include "SwitchBench.h"
#include "Pages.h"

#include <QFileInfo>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>
#include <cstdio>

namespace mitemite {
namespace {

constexpr int kSettleBeforeMs = 3000; // the first image and its prefetch land, as when a user starts holding
constexpr int kWaitSharpMs = 10000;

double percentile(QList<qint64> v, double p)
{
    if (v.isEmpty())
        return -1;
    std::sort(v.begin(), v.end());
    return double(v.at(std::min<qsizetype>(v.size() - 1, qsizetype(p * double(v.size() - 1) + 0.5))));
}

} // namespace

SwitchBench::SwitchBench(QQuickWindow *window, int steps, int intervalMs, QObject *parent)
    : QObject(parent), m_window(window), m_steps(steps), m_intervalMs(intervalMs)
{
}

void SwitchBench::start()
{
    connect(m_window, SIGNAL(imageShown(QString, QString)), this, SLOT(onShown(QString, QString)));
    m_clock.start();
    QTimer::singleShot(kSettleBeforeMs, this, [this] { press(false); });
}

void SwitchBench::press(bool repeat)
{
    Q_UNUSED(repeat)
    // what the → shortcut runs on each auto-repeat
    if (QObject *viewer = pageOf(m_window, "viewer"))
        QMetaObject::invokeMethod(viewer, "step", Q_ARG(QVariant, 1));
    Step s;
    s.path = m_window->property("viewerPath").toString();
    s.pressedAt = m_clock.elapsed();
    m_lastStepOf.insert(s.path, m_log.size());
    m_log.append(s);
    if (++m_done < m_steps)
        QTimer::singleShot(m_intervalMs, this, [this] { press(true); });
    else
        QTimer::singleShot(m_intervalMs, this, &SwitchBench::release);
}

void SwitchBench::release()
{
    QTimer::singleShot(kWaitSharpMs, this, &SwitchBench::report);
}

void SwitchBench::onShown(const QString &path, const QString &layer)
{
    const auto it = m_lastStepOf.constFind(path);
    if (it == m_lastStepOf.constEnd())
        return;
    Step &s = m_log[*it];
    const qint64 now = m_clock.elapsed();
    if (s.firstAt < 0) {
        s.firstAt = now;
        s.firstLayer = layer;
    }
    if (layer == QLatin1String("fit") && s.sharpAt < 0) {
        s.sharpAt = now;
        if (*it == m_log.size() - 1 && m_done >= m_steps)
            QTimer::singleShot(300, this, &SwitchBench::report);
    }
}

void SwitchBench::report()
{
    if (m_log.isEmpty())
        return;
    static bool reported = false;
    if (reported)
        return;
    reported = true;
    std::printf("step  image                 first layer  to first (ms)  to sharp (ms)\n");
    QList<qint64> inTime, all;
    int nothing = 0;
    for (qsizetype i = 0; i < m_log.size(); ++i) {
        const Step &s = m_log.at(i);
        const qint64 next = i + 1 < m_log.size() ? m_log.at(i + 1).pressedAt : -1;
        const qint64 first = s.firstAt >= 0 ? s.firstAt - s.pressedAt : -1;
        const bool shownInStep = first >= 0 && (next < 0 || s.firstAt <= next);
        if (shownInStep)
            inTime << first;
        if (first >= 0)
            all << first;
        if (!shownInStep && next >= 0)
            ++nothing;
        std::printf("%4lld  %-20s  %-11s  %13lld  %13lld\n", static_cast<long long>(i + 1),
                    qPrintable(QFileInfo(s.path).fileName()), qPrintable(s.firstLayer.isEmpty() ? QStringLiteral("-") : s.firstLayer),
                    static_cast<long long>(first), static_cast<long long>(s.sharpAt >= 0 ? s.sharpAt - s.pressedAt : -1));
    }
    const Step &last = m_log.constLast();
    std::printf("\nsteps %lld every %d ms; something visible before the next step: %lld of %lld\n",
                static_cast<long long>(m_log.size()), m_intervalMs, static_cast<long long>(inTime.size()),
                static_cast<long long>(m_log.size()));
    std::printf("time to first pixels, shown in time (ms): median %.0f  p95 %.0f\n", percentile(inTime, 0.5),
                percentile(inTime, 0.95));
    std::printf("time to first pixels, any (ms): median %.0f  p95 %.0f; steps passed with nothing new: %d\n",
                percentile(all, 0.5), percentile(all, 0.95), nothing);
    std::printf("final image: first %lld ms (%s), sharp %lld ms after its key press, %lld ms after release\n",
                static_cast<long long>(last.firstAt >= 0 ? last.firstAt - last.pressedAt : -1),
                qPrintable(last.firstLayer), static_cast<long long>(last.sharpAt >= 0 ? last.sharpAt - last.pressedAt : -1),
                static_cast<long long>(last.sharpAt >= 0 ? last.sharpAt - last.pressedAt - m_intervalMs : -1));
    std::fflush(stdout);
    emit finished();
}

} // namespace mitemite
