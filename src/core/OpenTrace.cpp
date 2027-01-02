#include "OpenTrace.h"

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QMutex>
#include <QSet>

#include <atomic>
#include <cstdio>
#include <ctime>
#include <unistd.h>

namespace mitemite::trace {
namespace {

std::atomic_bool g_on{qEnvironmentVariableIsSet("HX_MITEMITE_TRACE_OPEN")};
QMutex g_lock;
QSet<QByteArray> g_seen;

// 进程启动 (exec) 起的毫秒: /proc/self/stat 第 22 项是开机后的 tick, 与 CLOCK_BOOTTIME 同一时钟
double sinceProcessStart()
{
    static const double startMs = [] {
        QFile f(QStringLiteral("/proc/self/stat"));
        if (!f.open(QIODevice::ReadOnly))
            return -1.0;
        const QByteArray s = f.readAll();
        const QList<QByteArray> fields = s.mid(s.lastIndexOf(')') + 2).split(' '); // 从第 3 项起
        return fields.size() > 19 ? fields.at(19).toDouble() * 1000.0 / double(sysconf(_SC_CLK_TCK)) : -1.0;
    }();
    timespec now{};
    clock_gettime(CLOCK_BOOTTIME, &now);
    const double nowMs = double(now.tv_sec) * 1000.0 + double(now.tv_nsec) / 1e6;
    return startMs < 0 ? 0 : nowMs - startMs;
}

} // namespace

void enable()
{
    g_on = true;
}

bool enabled()
{
    return g_on;
}

void mark(const char *what, const char *detail)
{
    if (!g_on)
        return;
    const double ms = sinceProcessStart();
    const QMutexLocker guard(&g_lock);
    if (g_seen.contains(what))
        return;
    g_seen.insert(what);
    std::printf("open-trace %8.1f %s%s%s\n", ms, what, detail ? " " : "", detail ? detail : "");
    std::fflush(stdout);
}

bool seen(const char *what)
{
    if (!g_on)
        return false;
    const QMutexLocker guard(&g_lock);
    return g_seen.contains(what);
}

} // namespace mitemite::trace
