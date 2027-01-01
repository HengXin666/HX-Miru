#include "MprisAdaptors.h"

#include "MediaSession.h"
#include "Mpris.h"

#include <QGuiApplication>

namespace mitemite {

MprisRootAdaptor::MprisRootAdaptor(Mpris *m) : QDBusAbstractAdaptor(m), m_(m) {}

QString MprisRootAdaptor::identity() const
{
    return QStringLiteral("HX-MiteMite");
}

QString MprisRootAdaptor::desktopEntry() const
{
    return QStringLiteral("hx-mitemite");
}

QStringList MprisRootAdaptor::mimeTypes() const
{
    return {QStringLiteral("video/mp4"), QStringLiteral("video/x-matroska"), QStringLiteral("video/webm"),
            QStringLiteral("video/x-msvideo"), QStringLiteral("video/quicktime"), QStringLiteral("video/mp2t")};
}

void MprisRootAdaptor::Raise()
{
    m_->raise();
}

void MprisRootAdaptor::Quit()
{
    m_->quit();
}

MprisPlayerAdaptor::MprisPlayerAdaptor(Mpris *m) : QDBusAbstractAdaptor(m), m_(m)
{
    connect(m, &Mpris::seeked, this, &MprisPlayerAdaptor::Seeked);
}

QString MprisPlayerAdaptor::playbackStatus() const { return m_->playbackStatus(); }
double MprisPlayerAdaptor::rate() const { return m_->rate(); }
void MprisPlayerAdaptor::setRate(double r) { m_->setRate(r); }
QVariantMap MprisPlayerAdaptor::metadata() const { return m_->metadata(); }
double MprisPlayerAdaptor::volume() const { return m_->volume(); }
void MprisPlayerAdaptor::setVolume(double v) { m_->setVolume(v); }
qlonglong MprisPlayerAdaptor::position() const { return m_->positionUs(); }
double MprisPlayerAdaptor::minimumRate() const { return MediaSession::kMinSpeed; }
double MprisPlayerAdaptor::maximumRate() const { return MediaSession::kMaxSpeed; }
bool MprisPlayerAdaptor::canGoNext() const { return m_->session()->canNext(); }
bool MprisPlayerAdaptor::canGoPrevious() const { return m_->session()->canPrevious(); }
bool MprisPlayerAdaptor::canPlay() const { return m_->canPlay(); }
bool MprisPlayerAdaptor::canSeek() const { return m_->canSeek(); }

void MprisPlayerAdaptor::Next() { m_->session()->next(); }
void MprisPlayerAdaptor::Previous() { m_->session()->previous(); }
void MprisPlayerAdaptor::Pause() { m_->session()->pause(); }
void MprisPlayerAdaptor::PlayPause() { m_->session()->togglePause(); }
void MprisPlayerAdaptor::Stop() { m_->session()->stop(); }
void MprisPlayerAdaptor::Play() { m_->session()->play(); }
void MprisPlayerAdaptor::Seek(qlonglong offset) { m_->session()->seekBy(double(offset) / 1e6); }
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &trackId, qlonglong position)
{
    m_->setPosition(trackId, position);
}
void MprisPlayerAdaptor::OpenUri(const QString &uri) { m_->openUri(uri); }

} // namespace mitemite
