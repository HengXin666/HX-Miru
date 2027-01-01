// org.hx.MiteMite1 at /org/hx/MiteMite1: HX-MiteMite's own surface for scripts and agents, beside MPRIS2.
//   Status() -> s        JSON of MediaSession::status(): state, file, title, position, duration, paused ...
//   Open(s path) -> b    opens a local file or folder in the window, as a second launch would
//   GrabFrame(s out) -> s the current frame of the open video, decoded by a private headless mpv on a worker thread,
//                        written to out (png, jpg or webp) and its path returned; nothing appears on screen.
//                        out must lie under /tmp, $XDG_RUNTIME_DIR, the cache or the Pictures folder, so the call is
//                        no general file-writing primitive
// Errors: org.hx.MiteMite1.Error.{NoVideo, InvalidPath, Failed}
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>

#include <functional>

namespace mitemite {

class MediaSession;

class ControlBus : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.hx.MiteMite1")

public:
    static inline const QString kService = QStringLiteral("org.hx.MiteMite1");
    static inline const QString kObjectPath = QStringLiteral("/org/hx/MiteMite1");

    ControlBus(MediaSession *session, std::function<void(const QString &)> open, const QDBusConnection &bus,
               QObject *parent = nullptr);
    ~ControlBus() override;

    bool registered() const { return m_registered; }
    // out is absolute, an image suffix, in an existing folder under one of the allowed roots
    static bool allowedOutput(const QString &out, QString *why);

public slots:
    QString Status();
    bool Open(const QString &path);
    QString GrabFrame(const QString &outPath);

private:
    MediaSession *m_session;
    std::function<void(const QString &)> m_open;
    QDBusConnection m_bus;
    bool m_registered = false;
    bool m_ownsName = false;
};

} // namespace mitemite
