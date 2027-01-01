// Keeps the screen on and the session active while a video plays (libmpv in render mode does not): the desktop
// portal's Inhibit (idle), else org.freedesktop.ScreenSaver.Inhibit. Pausing, stopping, leaving the player or quitting
// lets go; a crash lets go too, since both services drop what a vanished bus client held. HX-Tokei reads the same
// inhibition as "watching", not idle
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QTimer>

namespace mitemite {

class MediaSession;

class IdleInhibitor : public QObject
{
    Q_OBJECT

public:
    enum class Backend { None, Portal, ScreenSaver };

    // releaseDelayMs: how long a pause waits before letting go, so switching episodes does not flicker
    IdleInhibitor(MediaSession *session, const QDBusConnection &bus, int releaseDelayMs = 1000,
                  QObject *parent = nullptr);
    ~IdleInhibitor() override;

    bool held() const { return m_phase == Phase::Held; }
    Backend backend() const { return m_backend; }

signals:
    void heldChanged(bool held);

private:
    // Released → Requesting → Held → Released; a change of mind while Requesting is settled when the reply lands
    enum class Phase { Released, Requesting, Held };

    bool wanted() const;
    void reconcile();
    void request();
    void requestScreenSaver();
    void granted(Backend backend, const QString &portalHandle, uint cookie);
    void release(bool blocking);

    MediaSession *m_session;
    QDBusConnection m_bus;
    Phase m_phase = Phase::Released;
    Backend m_backend = Backend::None;
    QString m_handle; // portal Request object
    uint m_cookie = 0; // ScreenSaver cookie
    bool m_unavailable = false; // neither service answered; tried again on the next play
    QTimer m_releaseDelay;
};

} // namespace mitemite
