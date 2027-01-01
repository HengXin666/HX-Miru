#include "DesktopBus.h"

#include "ControlBus.h"
#include "IdleInhibitor.h"
#include "Mpris.h"

namespace mitemite {

DesktopBus::DesktopBus(MediaSession *session, Hooks hooks, const QDBusConnection &bus, QObject *parent)
    : QObject(parent),
      m_mpris(std::make_unique<Mpris>(session, Mpris::Hooks{hooks.raise, hooks.quit, hooks.open}, bus)),
      m_inhibitor(std::make_unique<IdleInhibitor>(session, bus)),
      m_control(std::make_unique<ControlBus>(session, hooks.open, bus))
{
}

DesktopBus::~DesktopBus() = default;

} // namespace mitemite
