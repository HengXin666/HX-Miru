#include "SingleInstance.h"

#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>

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

bool SingleInstance::handOff(const QString &path, const QString &activationToken) const
{
    QLocalSocket s;
    s.connectToServer(m_socketPath);
    if (!s.waitForConnected(kConnectMs))
        return false;
    s.write(request(path, activationToken));
    if (!s.waitForBytesWritten(kReplyMs))
        return false;
    while (!s.canReadLine())
        if (!s.waitForReadyRead(kReplyMs))
            return false;
    return s.readLine() == "ok\n";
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
