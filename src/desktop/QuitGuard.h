// SIGTERM (logout, systemd, webx stop), SIGINT (Ctrl-C) and SIGHUP end HX-MiteMite the way closing the window does:
// the watch position goes into progress.json first, then the event loop exits with 0 (the upgrade contract's rule 5).
// The handler only writes the signal number to a socket pair; the event loop reads it (the self-pipe trick), since
// nothing else is safe inside a signal handler
#pragma once

#include <QObject>

#include <functional>

class QSocketNotifier;

namespace mitemite {

class QuitGuard : public QObject
{
    Q_OBJECT

public:
    // The first QuitGuard installs the handlers; false when the socket pair or sigaction failed
    explicit QuitGuard(QObject *parent = nullptr);
    ~QuitGuard() override;

    bool installed() const { return m_notifier != nullptr; }

signals:
    void quitRequested(int signal);

private:
    QSocketNotifier *m_notifier = nullptr;
};

class MediaSession;

// What every way out runs once: save the player's progress, close the windows (the QML onClosing saves the rest),
// exit 0. recordHistory is the 记录播放历史 setting
void quitSaving(MediaSession &session, bool recordHistory);

} // namespace mitemite
