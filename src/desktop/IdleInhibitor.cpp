#include "IdleInhibitor.h"

#include "MediaSession.h"

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace mitemite {

namespace {

const QString kPortal = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kScreenSaver = QStringLiteral("org.freedesktop.ScreenSaver");
constexpr uint kPortalIdle = 8; // org.freedesktop.portal.Inhibit flags: 8 = idle
const QString kReason = QStringLiteral("正在播放视频");

} // namespace

IdleInhibitor::IdleInhibitor(MediaSession *session, const QDBusConnection &bus, int releaseDelayMs, QObject *parent)
    : QObject(parent), m_session(session), m_bus(bus)
{
    m_releaseDelay.setSingleShot(true);
    m_releaseDelay.setInterval(releaseDelayMs);
    connect(&m_releaseDelay, &QTimer::timeout, this, &IdleInhibitor::reconcile);
    connect(m_session, &MediaSession::stateChanged, this, [this] {
        if (wanted()) {
            m_releaseDelay.stop();
            reconcile();
        } else if (m_phase == Phase::Held && !m_releaseDelay.isActive()) {
            m_releaseDelay.start();
        } else {
            m_unavailable = false; // the next play asks again
        }
    });
    reconcile();
}

IdleInhibitor::~IdleInhibitor()
{
    if (m_phase == Phase::Held)
        release(true);
}

bool IdleInhibitor::wanted() const
{
    return m_session->state() == MediaSession::State::Playing;
}

void IdleInhibitor::reconcile()
{
    if (m_phase == Phase::Requesting || !m_bus.isConnected())
        return;
    if (wanted() && m_phase == Phase::Released && !m_unavailable)
        request();
    else if (!wanted() && m_phase == Phase::Held)
        release(false);
}

void IdleInhibitor::request()
{
    m_phase = Phase::Requesting;
    QDBusMessage call = QDBusMessage::createMethodCall(kPortal, kPortalPath, QStringLiteral("org.freedesktop.portal.Inhibit"),
                                                       QStringLiteral("Inhibit"));
    call << QString() << kPortalIdle << QVariantMap{{QStringLiteral("reason"), kReason}};
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> r = *w;
        if (r.isError()) {
            requestScreenSaver();
            return;
        }
        granted(Backend::Portal, r.value().path(), 0);
    });
}

void IdleInhibitor::requestScreenSaver()
{
    QDBusMessage call = QDBusMessage::createMethodCall(kScreenSaver, QStringLiteral("/ScreenSaver"), kScreenSaver,
                                                       QStringLiteral("Inhibit"));
    call << QStringLiteral("hx-mitemite") << kReason;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<uint> r = *w;
        if (r.isError()) {
            qWarning("[inhibit] neither the portal nor org.freedesktop.ScreenSaver: %s",
                     qPrintable(r.error().message()));
            m_phase = Phase::Released;
            m_unavailable = true;
            return;
        }
        granted(Backend::ScreenSaver, {}, r.value());
    });
}

void IdleInhibitor::granted(Backend backend, const QString &portalHandle, uint cookie)
{
    m_phase = Phase::Held;
    m_backend = backend;
    m_handle = portalHandle;
    m_cookie = cookie;
    emit heldChanged(true);
    if (!wanted()) // paused while the request was on its way
        release(false);
}

void IdleInhibitor::release(bool blocking)
{
    QDBusMessage call = m_backend == Backend::Portal
        ? QDBusMessage::createMethodCall(kPortal, m_handle, QStringLiteral("org.freedesktop.portal.Request"),
                                         QStringLiteral("Close"))
        : QDBusMessage::createMethodCall(kScreenSaver, QStringLiteral("/ScreenSaver"), kScreenSaver,
                                         QStringLiteral("UnInhibit"));
    if (m_backend == Backend::ScreenSaver)
        call << m_cookie;
    if (blocking) // quitting: the event loop that would send an async call is gone
        m_bus.call(call, QDBus::Block, 1000);
    else
        m_bus.asyncCall(call, 5000);
    m_phase = Phase::Released;
    m_backend = Backend::None;
    m_handle.clear();
    m_cookie = 0;
    emit heldChanged(false);
}

} // namespace mitemite
