#include "MediaSession.h"

#include "MpvCore.h"
#include "MpvFrameGrab.h"
#include "MpvItem.h"
#include "ProgressStore.h"

#include <QDateTime>
#include <QFileInfo>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>

namespace mitemite {

namespace {
constexpr double kJumpSeconds = 1.0;
}

MediaSession::MediaSession(QObject *parent) : QObject(parent) {}

void MediaSession::setPlayer(QObject *item)
{
    if (item == m_player)
        return;
    m_player = item;
    auto *mpv = qobject_cast<MpvItem *>(item);
    attach(mpv ? mpv->core() : nullptr);
    emit playerChanged();
}

void MediaSession::attach(MpvCore *core)
{
    if (core == m_core)
        return;
    for (const auto &c : std::as_const(m_links))
        disconnect(c);
    m_links.clear();
    m_core = core;
    if (core) {
        for (auto sig : {&MpvCore::pausedChanged, &MpvCore::pathChanged, &MpvCore::eofReachedChanged})
            m_links << connect(core, sig, this, &MediaSession::stateChanged);
        for (auto sig : {&MpvCore::pathChanged, &MpvCore::durationChanged, &MpvCore::mediaTitleChanged})
            m_links << connect(core, sig, this, &MediaSession::metadataChanged);
        m_links << connect(core, &MpvCore::volumeChanged, this, &MediaSession::volumeChanged);
        m_links << connect(core, &MpvCore::mutedChanged, this, &MediaSession::volumeChanged);
        m_links << connect(core, &MpvCore::speedChanged, this, &MediaSession::speedChanged);
        m_links << connect(core, &MpvCore::positionChanged, this, &MediaSession::onPosition);
        // the core goes with its MpvItem (the player page unloads)
        m_links << connect(core, &QObject::destroyed, this, [this] {
            emit stateChanged();
            emit metadataChanged();
        });
        m_lastPos = core->position();
        m_lastAt = QDateTime::currentMSecsSinceEpoch();
        m_lastPlaying = state() == State::Playing;
    }
    emit stateChanged();
    emit metadataChanged();
    emit volumeChanged();
    emit speedChanged();
}

QString MediaSession::title() const
{
    if (!m_title.isEmpty())
        return m_title;
    const QString p = path();
    return p.isEmpty() ? QString() : QFileInfo(p).completeBaseName();
}

void MediaSession::setTitle(const QString &t)
{
    if (t == m_title)
        return;
    m_title = t;
    emit metadataChanged();
}

void MediaSession::setAlbum(const QString &a)
{
    if (a == m_album)
        return;
    m_album = a;
    emit metadataChanged();
}

void MediaSession::setCanNext(bool on)
{
    if (on == m_canNext)
        return;
    m_canNext = on;
    emit metadataChanged();
}

void MediaSession::setCanPrevious(bool on)
{
    if (on == m_canPrevious)
        return;
    m_canPrevious = on;
    emit metadataChanged();
}

MediaSession::State MediaSession::state() const
{
    if (!m_core || m_core->path().isEmpty())
        return State::Stopped;
    return m_core->paused() || m_core->eofReached() ? State::Paused : State::Playing;
}

QString MediaSession::path() const
{
    return m_core ? m_core->path() : QString();
}

double MediaSession::position() const
{
    return m_core && !m_core->path().isEmpty() ? m_core->position() : 0.0;
}

double MediaSession::duration() const
{
    return m_core && !m_core->path().isEmpty() ? m_core->duration() : 0.0;
}

double MediaSession::volume() const
{
    return m_core ? m_core->volume() : 100.0;
}

double MediaSession::speed() const
{
    return m_core ? m_core->speed() : 1.0;
}

void MediaSession::play()
{
    if (m_core && !m_core->path().isEmpty())
        m_core->setPaused(false);
}

void MediaSession::pause()
{
    if (m_core && !m_core->path().isEmpty())
        m_core->setPaused(true);
}

void MediaSession::togglePause()
{
    if (state() == State::Playing)
        pause();
    else
        play();
}

void MediaSession::stop()
{
    pause();
    emit stopRequested();
}

void MediaSession::seekTo(double seconds)
{
    if (m_core && duration() > 0)
        m_core->seek(std::clamp(seconds, 0.0, duration()), false, true);
}

void MediaSession::seekBy(double seconds)
{
    seekTo(position() + seconds);
}

void MediaSession::setVolume(double percent)
{
    if (m_core) {
        m_core->setVolume(std::clamp(percent, 0.0, kMaxVolume));
        m_core->setMuted(false);
    }
}

void MediaSession::setSpeed(double speed)
{
    if (m_core)
        m_core->setSpeed(std::clamp(speed, kMinSpeed, kMaxSpeed));
}

bool MediaSession::saveProgress(bool recordHistory, const QString &stateDir) const
{
    if (duration() <= 0)
        return false;
    ProgressStore store(stateDir);
    if (store.readOnly())
        return false;
    store.update(path(), position(), duration(), recordHistory);
    return true;
}

QFuture<MediaSession::Frame> MediaSession::grabFrame() const
{
    const QString file = path();
    const double at = position();
    return QtConcurrent::run([file, at] {
        Frame f;
        if (file.isEmpty())
            f.error = QStringLiteral("no video is open");
        else
            f.image = MpvFrameGrab::grabAt(file, at, &f.error);
        return f;
    });
}

QJsonObject MediaSession::status() const
{
    static const char *const names[] = {"stopped", "playing", "paused"};
    return {
        {QStringLiteral("state"), QString::fromLatin1(names[int(state())])},
        {QStringLiteral("file"), path()},
        {QStringLiteral("title"), title()},
        {QStringLiteral("album"), m_album},
        {QStringLiteral("position"), position()},
        {QStringLiteral("duration"), duration()},
        {QStringLiteral("paused"), state() != State::Playing},
        {QStringLiteral("speed"), speed()},
        {QStringLiteral("volume"), volume()},
        {QStringLiteral("muted"), m_core ? m_core->muted() : false},
    };
}

void MediaSession::onPosition()
{
    const double pos = position();
    const qint64 at = QDateTime::currentMSecsSinceEpoch();
    const double expected = m_lastPos + (m_lastPlaying ? double(at - m_lastAt) / 1000.0 * speed() : 0.0);
    if (std::abs(pos - expected) > kJumpSeconds)
        emit positionJumped(pos);
    m_lastPos = pos;
    m_lastAt = at;
    m_lastPlaying = state() == State::Playing;
}

} // namespace mitemite
