// The session-bus side of HX-MiteMite, for the running instance only (not the shooter, benches or self test):
// MPRIS2, org.hx.MiteMite1 and the idle inhibition, all over one MediaSession. See docs/desktop-integration.md
#pragma once

#include <QDBusConnection>
#include <QObject>

#include <functional>
#include <memory>

namespace mitemite {

class ControlBus;
class IdleInhibitor;
class MediaSession;
class Mpris;

class DesktopBus : public QObject
{
    Q_OBJECT

public:
    struct Hooks
    {
        std::function<void()> raise;               // bring the window up
        std::function<void()> quit;                // MPRIS Quit
        std::function<void(const QString &)> open; // a file or folder, as a second launch hands it over
    };

    DesktopBus(MediaSession *session, Hooks hooks, const QDBusConnection &bus = QDBusConnection::sessionBus(),
               QObject *parent = nullptr);
    ~DesktopBus() override;

    Mpris *mpris() const { return m_mpris.get(); }
    IdleInhibitor *inhibitor() const { return m_inhibitor.get(); }
    ControlBus *control() const { return m_control.get(); }

private:
    std::unique_ptr<Mpris> m_mpris;
    std::unique_ptr<IdleInhibitor> m_inhibitor;
    std::unique_ptr<ControlBus> m_control;
};

} // namespace mitemite
