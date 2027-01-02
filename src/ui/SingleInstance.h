// One HX-MiteMite per user: a launch with a running instance hands its file to it over a local socket and exits, as
// PotPlayer and ImageGlass do, so opening files from the file manager reuses the window (each instance costs
// about 240 MiB). The socket lives in $XDG_RUNTIME_DIR, so it is per user and per session
#pragma once

#include <QLocalServer>
#include <QObject>

namespace mitemite {

class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(const QString &socketPath, QObject *parent = nullptr);

    // $XDG_RUNTIME_DIR/hx-mitemite.sock (QStandardPaths::RuntimeLocation)
    static QString defaultSocketPath();
    // Gives path (empty: just raise) and token to the running instance; true when it took them. Plain POSIX
    // socket calls, no Qt event machinery: it runs before QGuiApplication, so a launch that only hands its file
    // over never connects to the display
    static bool handOff(const QString &socketPath, const QString &path, const QString &activationToken);
    bool handOff(const QString &path, const QString &activationToken) const
    {
        return handOff(m_socketPath, path, activationToken);
    }
    // Becomes the running instance; false when another one holds the socket
    bool listen();
    // Stops being the running instance (before starting an updated build, which would hand itself back otherwise)
    void close() { m_server.close(); }

signals:
    void received(const QString &path, const QString &activationToken);

private:
    void onConnection();

    QString m_socketPath;
    QLocalServer m_server;
};

} // namespace mitemite
