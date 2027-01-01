#include "ControlBus.h"

#include "MediaSession.h"

#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QStandardPaths>

namespace mitemite {

namespace {

const QString kNoVideo = QStringLiteral("org.hx.MiteMite1.Error.NoVideo");
const QString kInvalidPath = QStringLiteral("org.hx.MiteMite1.Error.InvalidPath");
const QString kFailed = QStringLiteral("org.hx.MiteMite1.Error.Failed");

QStringList allowedRoots()
{
    QStringList roots{QDir::tempPath(), QStringLiteral("/tmp"),
                      QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation),
                      QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation),
                      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)};
    QStringList out;
    for (const QString &r : roots) {
        const QString c = QFileInfo(r).canonicalFilePath();
        if (!c.isEmpty() && c != QStringLiteral("/"))
            out << c;
    }
    return out;
}

} // namespace

ControlBus::ControlBus(MediaSession *session, std::function<void(const QString &)> open, const QDBusConnection &bus,
                       QObject *parent)
    : QObject(parent), m_session(session), m_open(std::move(open)), m_bus(bus)
{
    if (!m_bus.isConnected())
        return;
    if (!m_bus.registerObject(kObjectPath, this, QDBusConnection::ExportAllSlots)) {
        qWarning("[mitemite1] cannot register %s", qPrintable(kObjectPath));
        return;
    }
    m_registered = true;
    // a second instance (--new-window) keeps the object on its unique name only
    m_ownsName = m_bus.registerService(kService);
    if (!m_ownsName)
        qWarning("[mitemite1] %s is taken: %s", qPrintable(kService), qPrintable(m_bus.lastError().message()));
}

ControlBus::~ControlBus()
{
    if (m_ownsName)
        m_bus.unregisterService(kService);
    if (m_registered)
        m_bus.unregisterObject(kObjectPath);
}

bool ControlBus::allowedOutput(const QString &out, QString *why)
{
    const QFileInfo fi(out);
    if (!fi.isAbsolute()) {
        *why = QStringLiteral("the path must be absolute");
        return false;
    }
    const QString suffix = fi.suffix().toLower();
    if (suffix != u"png" && suffix != u"jpg" && suffix != u"jpeg" && suffix != u"webp") {
        *why = QStringLiteral("the file must end in .png, .jpg or .webp");
        return false;
    }
    if (fi.isSymLink() || (fi.exists() && !fi.isFile())) {
        *why = QStringLiteral("the path is not a plain file");
        return false;
    }
    const QString dir = QFileInfo(fi.absolutePath()).canonicalFilePath();
    if (dir.isEmpty()) {
        *why = QStringLiteral("the folder does not exist");
        return false;
    }
    for (const QString &root : allowedRoots())
        if (dir == root || dir.startsWith(root + u'/'))
            return true;
    *why = QStringLiteral("the folder must be under /tmp, $XDG_RUNTIME_DIR, the cache or Pictures");
    return false;
}

QString ControlBus::Status()
{
    return QString::fromUtf8(QJsonDocument(m_session->status()).toJson(QJsonDocument::Compact));
}

bool ControlBus::Open(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.isAbsolute() || !fi.exists()) {
        sendErrorReply(kInvalidPath, QStringLiteral("no such file or folder: ") + path);
        return false;
    }
    if (m_open)
        m_open(fi.absoluteFilePath());
    return true;
}

QString ControlBus::GrabFrame(const QString &outPath)
{
    QString why;
    if (!allowedOutput(outPath, &why)) {
        sendErrorReply(kInvalidPath, why);
        return {};
    }
    if (m_session->state() == MediaSession::State::Stopped) {
        sendErrorReply(kNoVideo, QStringLiteral("no video is open"));
        return {};
    }
    // answered when the frame is written; the caller's D-Bus timeout (25 s by default) covers the decode
    setDelayedReply(true);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    auto *watcher = new QFutureWatcher<MediaSession::Frame>(this);
    connect(watcher, &QFutureWatcher<MediaSession::Frame>::finished, this, [watcher, call, bus, outPath]() mutable {
        watcher->deleteLater();
        const MediaSession::Frame f = watcher->result();
        if (f.image.isNull()) {
            bus.send(call.createErrorReply(kFailed, f.error.isEmpty() ? QStringLiteral("no frame") : f.error));
            return;
        }
        if (!f.image.save(outPath)) {
            bus.send(call.createErrorReply(kFailed, QStringLiteral("cannot write ") + outPath));
            return;
        }
        bus.send(call.createReply(outPath));
    });
    watcher->setFuture(m_session->grabFrame());
    return {};
}

} // namespace mitemite
