// The one player the desktop sees: MPRIS2, idle inhibition, org.hx.MiteMite1 and the quit signals read and drive the
// video through this object only. The player page attaches its MpvItem (qml/MediaSessionLink.qml) while it shows a
// video and detaches it when it leaves; titles and the episode list stay in QML, which answers next/previous
#pragma once

#include "MpvCore.h"

#include <QFuture>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointer>

namespace mitemite {

class MediaSession : public QObject
{
    Q_OBJECT
    // MpvItem from QML; null: no video
    Q_PROPERTY(QObject *player READ player WRITE setPlayer NOTIFY playerChanged)
    // what the media widgets show: 第 3 話 (or the file name), and the anime folder as album and artist
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY metadataChanged)
    Q_PROPERTY(QString album READ album WRITE setAlbum NOTIFY metadataChanged)
    Q_PROPERTY(bool canNext READ canNext WRITE setCanNext NOTIFY metadataChanged)
    Q_PROPERTY(bool canPrevious READ canPrevious WRITE setCanPrevious NOTIFY metadataChanged)

public:
    enum class State { Stopped, Playing, Paused };

    struct Frame
    {
        QImage image;
        QString error;
    };

    explicit MediaSession(QObject *parent = nullptr);

    QObject *player() const { return m_player; }
    void setPlayer(QObject *item);
    // The core itself, for callers without an MpvItem (tests, the headless bus host)
    void attach(MpvCore *core);
    MpvCore *core() const { return m_core; }

    QString title() const;
    void setTitle(const QString &t);
    QString album() const { return m_album; }
    void setAlbum(const QString &a);
    bool canNext() const { return m_canNext; }
    void setCanNext(bool on);
    bool canPrevious() const { return m_canPrevious; }
    void setCanPrevious(bool on);

    // Stopped: nothing attached or no file loaded
    State state() const;
    QString path() const;
    double position() const;
    double duration() const;
    double volume() const; // mpv percent, 0..130
    double speed() const;

    void play();
    void pause();
    void togglePause();
    // Pauses; the page leaves the player on stopRequested
    void stop();
    void seekTo(double seconds);
    void seekBy(double seconds);
    void setVolume(double percent);
    void setSpeed(double speed);
    void next() { emit nextRequested(); }
    void previous() { emit previousRequested(); }

    // The resume position of the open video into ProgressStore (stateDir empty: the user's), false when there is none
    bool saveProgress(bool recordHistory, const QString &stateDir = {}) const;
    // The open file at the current position, decoded by a private headless mpv on a worker thread
    QFuture<Frame> grabFrame() const;
    // {state, file, title, album, position, duration, paused, speed, volume, muted}
    QJsonObject status() const;

    static constexpr double kMinSpeed = 0.25;
    static constexpr double kMaxSpeed = 4.0;
    static constexpr double kMaxVolume = 130.0;

signals:
    void playerChanged();
    void stateChanged();
    void metadataChanged();
    void volumeChanged();
    void speedChanged();
    // a seek or a new position that playback did not reach by itself
    void positionJumped(double seconds);
    void nextRequested();
    void previousRequested();
    void stopRequested();

private:
    void onPosition();

    QPointer<QObject> m_player;
    QPointer<MpvCore> m_core;
    QList<QMetaObject::Connection> m_links;
    QString m_title;
    QString m_album;
    bool m_canNext = false;
    bool m_canPrevious = false;
    // last position sample: a position off the extrapolation by more than a second is a jump
    double m_lastPos = 0;
    qint64 m_lastAt = 0;
    bool m_lastPlaying = false;
};

} // namespace mitemite
