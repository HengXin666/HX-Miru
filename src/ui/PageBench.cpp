#include "PageBench.h"

#include <QCoreApplication>
#include <QDir>
#include <QQuickWindow>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <cstdio>

namespace mitemite {
namespace {

constexpr int kStartMs = 2500; // the window's first frames and the folder's first thumbnails
constexpr int kEveryMs = 1000;
constexpr int kWindowMs = 800;

double median(std::vector<double> v)
{
    if (v.empty())
        return -1;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

} // namespace

PageBench::PageBench(QQuickWindow *window, const QString &dir, int rounds, QObject *parent)
    : QObject(parent), m_window(window), m_rounds(std::max(1, rounds))
{
    const QStringList images = QDir(dir).entryList({QStringLiteral("*.jpg"), QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    if (!images.isEmpty())
        m_image = QDir(dir).filePath(images.constFirst());
    for (int r = 0; r < m_rounds; ++r)
        m_order << QStringLiteral("viewer") << QStringLiteral("grid") << QStringLiteral("recent")
                << QStringLiteral("anime") << QStringLiteral("settings");
    m_order << QStringLiteral("grid");
}

void PageBench::start()
{
    connect(m_window, &QQuickWindow::afterAnimating, this, [this] {
        const qint64 now = m_clock.nsecsElapsed();
        if (m_measuring) {
            const double dt = double(now - m_last) / 1e6;
            if (m_cur.first < 0)
                m_cur.first = double(now - m_callAt) / 1e6;
            else
                m_cur.worst = std::max(m_cur.worst, dt);
            if (dt > 20)
                ++m_cur.slow;
            if (m_cur.shown < 0 && settled(m_cur.key))
                m_cur.shown = double(now - m_callAt) / 1e6;
        }
        m_last = now;
        m_window->update(); // every frame, as while something moves: the intervals are the frame times
    });
    m_clock.start();
    m_window->update();
    std::printf("page switches every %d ms, %d rounds (round 1 makes the pages)\n", kEveryMs, m_rounds);
    std::printf("switch          first (ms)  worst (ms)  >20ms  shown (ms)\n");
    QTimer::singleShot(kStartMs, this, &PageBench::next);
}

// shown: the window's mode is the page and, with a PageHost (objectName pageHost), the page is its current one and
// has stopped moving
bool PageBench::settled(const QString &key) const
{
    if (m_window->property("mode").toString() != key)
        return false;
    const QObject *host = m_window->findChild<QObject *>(QStringLiteral("pageHost"));
    return !host || host->property("settled").toBool();
}

void PageBench::call(const QString &key)
{
    if (key == QLatin1String("viewer"))
        QMetaObject::invokeMethod(m_window, "showImage", Q_ARG(QVariant, m_image));
    else if (key == QLatin1String("grid"))
        QMetaObject::invokeMethod(m_window, "showGrid");
    else if (key == QLatin1String("recent"))
        QMetaObject::invokeMethod(m_window, "showRecent");
    else if (key == QLatin1String("anime"))
        QMetaObject::invokeMethod(m_window, "showAnime");
    else if (key == QLatin1String("settings"))
        QMetaObject::invokeMethod(m_window, "openSettings", Q_ARG(QVariant, QStringLiteral("通用")));
}

void PageBench::next()
{
    if (m_step >= int(m_order.size())) {
        report();
        return;
    }
    const QString key = m_order.at(m_step);
    m_cur = Switch{};
    m_cur.key = key;
    m_cur.round = m_step / 5 + 1;
    m_callAt = m_clock.nsecsElapsed();
    m_last = m_callAt;
    m_measuring = true;
    call(key);
    m_window->update();
    ++m_step;
    QTimer::singleShot(kWindowMs, this, &PageBench::close);
    QTimer::singleShot(kEveryMs, this, &PageBench::next);
}

void PageBench::close()
{
    m_measuring = false;
    m_log.push_back(m_cur);
    std::printf("r%d %-10s  %10.1f  %10.1f  %5d  %10.1f\n", m_cur.round, qPrintable(m_cur.key), m_cur.first,
                m_cur.worst, m_cur.slow, m_cur.shown);
    std::fflush(stdout);
}

void PageBench::report()
{
    for (int r = 1; r <= m_rounds + 1; ++r) {
        std::vector<double> first, worst, shown;
        int slow = 0;
        for (const Switch &s : m_log)
            if (s.round == r) {
                first.push_back(s.first);
                worst.push_back(s.worst);
                shown.push_back(s.shown);
                slow += s.slow;
            }
        if (first.empty())
            continue;
        std::printf("round %d: first frame median %.1f ms, worst %.1f ms; longest frame median %.1f ms, worst %.1f ms; "
                    "frames >20ms %d; shown median %.0f ms, worst %.0f ms\n",
                    r, median(first), *std::max_element(first.begin(), first.end()), median(worst),
                    *std::max_element(worst.begin(), worst.end()), slow, median(shown),
                    *std::max_element(shown.begin(), shown.end()));
    }
    std::fflush(stdout);
    emit finished();
}

} // namespace mitemite
