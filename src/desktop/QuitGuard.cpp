#include "QuitGuard.h"

#include "MediaSession.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QSocketNotifier>
#include <QWindow>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

namespace mitemite {

namespace {

int g_fds[2] = {-1, -1};

void onSignal(int sig)
{
    const unsigned char b = static_cast<unsigned char>(sig);
    [[maybe_unused]] const ssize_t n = ::write(g_fds[0], &b, 1);
}

} // namespace

QuitGuard::QuitGuard(QObject *parent) : QObject(parent)
{
    if (g_fds[0] >= 0 || ::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, g_fds) != 0)
        return;
    struct sigaction sa = {};
    sa.sa_handler = onSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    for (int sig : {SIGTERM, SIGINT, SIGHUP})
        if (::sigaction(sig, &sa, nullptr) != 0)
            qWarning("[quit] cannot handle signal %d", sig);
    m_notifier = new QSocketNotifier(g_fds[1], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        unsigned char b = 0;
        if (::read(g_fds[1], &b, 1) == 1)
            emit quitRequested(b);
    });
}

QuitGuard::~QuitGuard()
{
    if (!m_notifier)
        return;
    struct sigaction sa = {};
    sa.sa_handler = SIG_DFL;
    for (int sig : {SIGTERM, SIGINT, SIGHUP})
        ::sigaction(sig, &sa, nullptr);
    ::close(g_fds[0]);
    ::close(g_fds[1]);
    g_fds[0] = g_fds[1] = -1;
}

void quitSaving(MediaSession &session, bool recordHistory)
{
    static bool quitting = false;
    if (quitting)
        return;
    quitting = true;
    session.saveProgress(recordHistory);
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        for (QWindow *w : QGuiApplication::topLevelWindows())
            if (w->isVisible())
                w->close();
    QMetaObject::invokeMethod(QCoreApplication::instance(), [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
}

} // namespace mitemite
