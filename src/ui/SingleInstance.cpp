#include "SingleInstance.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QScopeGuard>
#include <QStandardPaths>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace mitemite {
namespace {

constexpr int kConnectMs = 300;
constexpr int kReplyMs = 2000;

// One request per connection: "open\t<token>\t<path>\n", answered "ok\n"
QByteArray request(const QString &path, const QString &token)
{
    return "open\t" + token.toUtf8() + '\t' + path.toUtf8() + '\n';
}

} // namespace

SingleInstance::SingleInstance(const QString &socketPath, QObject *parent) : QObject(parent), m_socketPath(socketPath)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::onConnection);
}

QString SingleInstance::defaultSocketPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)).filePath(QStringLiteral("hx-mitemite.sock"));
}

bool SingleInstance::handOff(const QString &socketPath, const QString &path, const QString &activationToken)
{
    const QByteArray name = QFile::encodeName(socketPath);
    sockaddr_un addr{};
    if (name.isEmpty() || size_t(name.size()) >= sizeof(addr.sun_path))
        return false;
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, name.constData(), size_t(name.size()));
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return false;
    const auto done = qScopeGuard([fd] { ::close(fd); });
    QDeadlineTimer deadline(kConnectMs);
    // a listening socket connects at once (ENOENT or ECONNREFUSED: nobody runs); EAGAIN when its backlog is full
    while (::connect(fd, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) < 0) {
        if (errno == EISCONN) // an interrupted connect finished meanwhile
            break;
        if ((errno != EAGAIN && errno != EINTR) || deadline.hasExpired())
            return false;
        ::usleep(2000);
    }
    const auto wait = [fd](short events, const QDeadlineTimer &until) {
        pollfd p{fd, events, 0};
        int r;
        do
            r = ::poll(&p, 1, int(std::max<qint64>(0, until.remainingTime())));
        while (r < 0 && errno == EINTR);
        return r > 0 && (p.revents & events);
    };
    deadline.setRemainingTime(kReplyMs);
    const QByteArray out = request(path, activationToken);
    for (qsizetype sent = 0; sent < out.size();) {
        const ssize_t n = ::send(fd, out.constData() + sent, size_t(out.size() - sent), MSG_NOSIGNAL);
        if (n > 0)
            sent += n;
        else if (n < 0 && errno != EAGAIN && errno != EINTR)
            return false;
        else if (!wait(POLLOUT, deadline))
            return false;
    }
    QByteArray reply;
    while (!reply.contains('\n')) {
        char buf[16];
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n > 0)
            reply.append(buf, n);
        else if (n == 0 || (errno != EAGAIN && errno != EINTR))
            return false;
        else if (!wait(POLLIN, deadline))
            return false;
    }
    return reply.left(reply.indexOf('\n') + 1) == "ok\n";
}

bool SingleInstance::listen()
{
    // QLocalServer with socket options binds in a temporary directory and renames over the path, which would take
    // the name from a live instance; so ask first, and clear only a file nobody answers on (a crashed instance)
    QLocalSocket probe;
    probe.connectToServer(m_socketPath);
    if (probe.waitForConnected(kConnectMs))
        return false;
    QLocalServer::removeServer(m_socketPath);
    return m_server.listen(m_socketPath);
}

void SingleInstance::onConnection()
{
    while (QLocalSocket *s = m_server.nextPendingConnection()) {
        connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        connect(s, &QLocalSocket::readyRead, this, [this, s] {
            if (!s->canReadLine())
                return;
            const QList<QByteArray> parts = s->readLine().chopped(1).split('\t');
            if (parts.size() < 3 || parts.at(0) != "open") {
                s->disconnectFromServer();
                return;
            }
            // the path may itself hold tabs
            const QString path = QString::fromUtf8(parts.mid(2).join('\t'));
            s->write("ok\n");
            s->flush();
            emit received(path, QString::fromUtf8(parts.at(1)));
        });
    }
}

} // namespace mitemite
