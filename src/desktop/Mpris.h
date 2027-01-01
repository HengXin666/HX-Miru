// MPRIS2 (org.mpris.MediaPlayer2.hx_mitemite): the Plasma media widget, the lock screen, media keys, KDE Connect and
// HX-Island's media card control the video through it. Structure after HXLoLi-Studio src/mpris. The bus name is
// held only while a video is open, so the image viewer never shows a media card; the object stays registered
#pragma once

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include <functional>

namespace mitemite {

class MediaSession;

class Mpris : public QObject
{
    Q_OBJECT

public:
    struct Hooks
    {
        std::function<void()> raise;
        std::function<void()> quit;
        std::function<void(const QString &)> open; // a local file from OpenUri
    };

    static inline const QString kService = QStringLiteral("org.mpris.MediaPlayer2.hx_mitemite");
    static inline const QString kObjectPath = QStringLiteral("/org/mpris/MediaPlayer2");

    // coverDir: where the current-frame covers go (empty: $XDG_CACHE_HOME/hx-mitemite/mpris)
    Mpris(MediaSession *session, Hooks hooks, const QDBusConnection &bus, const QString &coverDir = {},
          QObject *parent = nullptr);
    ~Mpris() override;

    // The name held now; empty while no video is open or the bus is missing
    QString serviceName() const { return m_service; }
    QString coverFile() const { return m_cover; }

    void raise();
    void quit();
    void openUri(const QString &uri);
    MediaSession *session() const { return m_session; }
    QString playbackStatus() const;
    QVariantMap metadata() const;
    qint64 positionUs() const;
    double volume() const;
    void setVolume(double v);
    double rate() const;
    void setRate(double r);
    void setPosition(const QDBusObjectPath &track, qint64 positionUs);
    bool canSeek() const;
    bool canPlay() const;

signals:
    void seeked(qint64 positionUs);

private:
    QDBusObjectPath trackPath() const;
    QVariantMap changing() const;
    void markDirty();
    void flush();
    void updateName();
    void releaseName();
    void onMetadata();
    void grabCover();
    void dropCover();

    MediaSession *m_session;
    Hooks m_hooks;
    QDBusConnection m_bus;
    bool m_registered = false;
    QString m_service;
    QVariantMap m_sent; // what the last PropertiesChanged said, so only changes go out
    bool m_flushQueued = false;
    QTimer m_release;   // the name is let go a moment after the video closes, not between two episodes
    QString m_coverDir;
    QString m_coverFor; // the file the cover (or the grab in flight) is of
    QString m_cover;
    QTimer m_coverDelay;
};

} // namespace mitemite
