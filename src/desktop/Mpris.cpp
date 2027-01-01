#include "Mpris.h"

#include "MediaSession.h"
#include "MprisAdaptors.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace mitemite {

namespace {

const QString kPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kNoTrack = QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack");
constexpr int kReleaseMs = 2000;
// the cover is the frame a moment after the file opens, past the resume seek
constexpr int kCoverDelayMs = 1500;
constexpr int kCoverEdge = 512;

QString hashOf(const QString &s)
{
    return QString::fromLatin1(QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Md5).toHex());
}

} // namespace

Mpris::Mpris(MediaSession *session, Hooks hooks, const QDBusConnection &bus, const QString &coverDir, QObject *parent)
    : QObject(parent), m_session(session), m_hooks(std::move(hooks)), m_bus(bus),
      m_coverDir(coverDir.isEmpty()
                     ? QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/hx-mitemite/mpris")
                     : coverDir)
{
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);
    m_release.setSingleShot(true);
    m_release.setInterval(kReleaseMs);
    connect(&m_release, &QTimer::timeout, this, &Mpris::releaseName);
    m_coverDelay.setSingleShot(true);
    m_coverDelay.setInterval(kCoverDelayMs);
    connect(&m_coverDelay, &QTimer::timeout, this, &Mpris::grabCover);

    if (!m_bus.isConnected()) {
        qWarning("[mpris] no session bus: %s", qPrintable(m_bus.lastError().message()));
        return;
    }
    if (!m_bus.registerObject(kObjectPath, this, QDBusConnection::ExportAdaptors)) {
        qWarning("[mpris] cannot register %s", qPrintable(kObjectPath));
        return;
    }
    m_registered = true;
    for (auto sig : {&MediaSession::stateChanged, &MediaSession::metadataChanged, &MediaSession::volumeChanged,
                     &MediaSession::speedChanged})
        connect(m_session, sig, this, &Mpris::markDirty);
    connect(m_session, &MediaSession::stateChanged, this, &Mpris::updateName);
    connect(m_session, &MediaSession::metadataChanged, this, &Mpris::onMetadata);
    connect(m_session, &MediaSession::positionJumped, this, [this](double s) { emit seeked(qint64(s * 1e6)); });
    m_sent = changing();
    updateName();
    onMetadata();
}

Mpris::~Mpris()
{
    dropCover();
    if (!m_registered)
        return;
    if (!m_service.isEmpty())
        m_bus.unregisterService(m_service);
    m_bus.unregisterObject(kObjectPath);
}

// Holds the name while a video is open; lets it go kReleaseMs after the last one closed
void Mpris::updateName()
{
    const bool open = m_session->state() != MediaSession::State::Stopped;
    if (open) {
        m_release.stop();
        if (!m_service.isEmpty())
            return;
        // a second instance (--new-window) takes the instance suffix the spec allows
        QString name = kService;
        if (!m_bus.registerService(name)) {
            name = kService + QStringLiteral(".instance") + QString::number(QCoreApplication::applicationPid());
            if (!m_bus.registerService(name)) {
                qWarning("[mpris] cannot own %s: %s", qPrintable(name), qPrintable(m_bus.lastError().message()));
                return;
            }
        }
        m_service = name;
        m_sent = changing();
        return;
    }
    if (!m_service.isEmpty() && !m_release.isActive())
        m_release.start();
}

void Mpris::releaseName()
{
    if (m_service.isEmpty() || m_session->state() != MediaSession::State::Stopped)
        return;
    m_bus.unregisterService(m_service);
    m_service.clear();
}

void Mpris::raise()
{
    if (m_hooks.raise)
        m_hooks.raise();
}

// Queued, so the D-Bus reply goes out first
void Mpris::quit()
{
    if (m_hooks.quit)
        QMetaObject::invokeMethod(this, m_hooks.quit, Qt::QueuedConnection);
}

void Mpris::openUri(const QString &uri)
{
    const QUrl url(uri);
    if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile()) && m_hooks.open)
        m_hooks.open(url.toLocalFile());
}

QString Mpris::playbackStatus() const
{
    switch (m_session->state()) {
    case MediaSession::State::Playing: return QStringLiteral("Playing");
    case MediaSession::State::Paused: return QStringLiteral("Paused");
    case MediaSession::State::Stopped: break;
    }
    return QStringLiteral("Stopped");
}

QDBusObjectPath Mpris::trackPath() const
{
    const QString p = m_session->path();
    if (p.isEmpty())
        return QDBusObjectPath(kNoTrack);
    // object paths allow only [A-Za-z0-9_]; file paths carry anything
    return QDBusObjectPath(QStringLiteral("/org/hx/MiteMite1/track/t") + hashOf(p));
}

QVariantMap Mpris::metadata() const
{
    QVariantMap m{{QStringLiteral("mpris:trackid"), QVariant::fromValue(trackPath())}};
    const QString p = m_session->path();
    if (p.isEmpty())
        return m;
    m.insert(QStringLiteral("xesam:title"), m_session->title());
    m.insert(QStringLiteral("xesam:url"), QString::fromUtf8(QUrl::fromLocalFile(p).toEncoded()));
    // the anime folder: albums and artists are what the media widgets print under the title
    if (!m_session->album().isEmpty()) {
        m.insert(QStringLiteral("xesam:album"), m_session->album());
        m.insert(QStringLiteral("xesam:artist"), QStringList{m_session->album()});
    }
    if (m_session->duration() > 0)
        m.insert(QStringLiteral("mpris:length"), qlonglong(m_session->duration() * 1e6));
    if (!m_cover.isEmpty() && m_coverFor == p)
        m.insert(QStringLiteral("mpris:artUrl"), QString::fromUtf8(QUrl::fromLocalFile(m_cover).toEncoded()));
    return m;
}

qint64 Mpris::positionUs() const
{
    return qint64(m_session->position() * 1e6);
}

// MPRIS 1.0 is mpv's 100%
double Mpris::volume() const
{
    return m_session->volume() / 100.0;
}

void Mpris::setVolume(double v)
{
    m_session->setVolume(v * 100.0);
}

double Mpris::rate() const
{
    return m_session->speed();
}

// The spec asks a rate of 0 to pause rather than to be set
void Mpris::setRate(double r)
{
    if (r <= 0)
        m_session->pause();
    else
        m_session->setSpeed(r);
}

void Mpris::setPosition(const QDBusObjectPath &track, qint64 positionUs)
{
    const double s = double(positionUs) / 1e6;
    if (!canSeek() || track != trackPath() || s < 0 || s > m_session->duration())
        return;
    m_session->seekTo(s);
}

bool Mpris::canSeek() const
{
    return m_session->duration() > 0;
}

bool Mpris::canPlay() const
{
    return m_session->state() != MediaSession::State::Stopped;
}

// Properties that change; Position never goes out in PropertiesChanged (the spec), jumps go out as Seeked
QVariantMap Mpris::changing() const
{
    return {
        {QStringLiteral("PlaybackStatus"), playbackStatus()},
        {QStringLiteral("Metadata"), metadata()},
        {QStringLiteral("Volume"), volume()},
        {QStringLiteral("Rate"), rate()},
        {QStringLiteral("CanGoNext"), m_session->canNext()},
        {QStringLiteral("CanGoPrevious"), m_session->canPrevious()},
        {QStringLiteral("CanPlay"), canPlay()},
        {QStringLiteral("CanPause"), canPlay()},
        {QStringLiteral("CanSeek"), canSeek()},
    };
}

// Several changes in one turn of the event loop go out as one PropertiesChanged
void Mpris::markDirty()
{
    if (m_flushQueued)
        return;
    m_flushQueued = true;
    QMetaObject::invokeMethod(this, &Mpris::flush, Qt::QueuedConnection);
}

void Mpris::flush()
{
    m_flushQueued = false;
    const QVariantMap now = changing();
    QVariantMap diff;
    for (auto it = now.begin(); it != now.end(); ++it)
        if (m_sent.value(it.key()) != it.value())
            diff.insert(it.key(), it.value());
    m_sent = now;
    if (diff.isEmpty() || m_service.isEmpty())
        return;
    QDBusMessage sig = QDBusMessage::createSignal(kObjectPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                  QStringLiteral("PropertiesChanged"));
    sig << kPlayerIface << diff << QStringList();
    m_bus.send(sig);
}

// A new file gets a new cover; the old one is deleted
void Mpris::onMetadata()
{
    const QString p = m_session->path();
    if (p == m_coverFor)
        return;
    dropCover();
    m_coverFor = p;
    if (!p.isEmpty())
        m_coverDelay.start();
    else
        m_coverDelay.stop();
}

void Mpris::grabCover()
{
    const QString file = m_coverFor;
    auto *watcher = new QFutureWatcher<MediaSession::Frame>(this);
    connect(watcher, &QFutureWatcher<MediaSession::Frame>::finished, this, [this, watcher, file] {
        watcher->deleteLater();
        const MediaSession::Frame f = watcher->result();
        if (file != m_coverFor || f.image.isNull()) // another file opened meanwhile, or no frame
            return;
        QDir().mkpath(m_coverDir);
        const QString out = m_coverDir + QStringLiteral("/cover-") + hashOf(file) + QStringLiteral(".jpg");
        const QImage img = f.image.width() > kCoverEdge || f.image.height() > kCoverEdge
                               ? f.image.scaled(kCoverEdge, kCoverEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                               : f.image;
        if (!img.save(out, "JPG", 85))
            return;
        m_cover = out;
        markDirty();
    });
    watcher->setFuture(m_session->grabFrame());
}

void Mpris::dropCover()
{
    if (!m_cover.isEmpty())
        QFile::remove(m_cover);
    m_cover.clear();
}

} // namespace mitemite
