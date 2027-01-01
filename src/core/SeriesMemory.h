// 按番剧记住: per folder (one folder is one series), the audio language, subtitle track, subtitle delay, volume and
// speed last picked while playing any episode in it, so the next episode starts the same. <state>/series.json
#pragma once

#include "update/state_file.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

namespace mitemite {

// A track as remembered: what identifies "the same track" in another episode, not its id
struct TrackPref
{
    bool off = false;  // subtitles turned off
    QString lang;      // external::trackLang code
    QString title;
    bool external = false;
    bool operator==(const TrackPref &) const = default;
};

struct SeriesPrefs
{
    std::optional<TrackPref> audio;
    std::optional<TrackPref> sub;
    std::optional<double> subDelay; // seconds
    std::optional<double> volume;   // mpv percent
    std::optional<double> speed;
    QDateTime updated;
    bool isEmpty() const { return !audio && !sub && !subDelay && !volume && !speed; }
};

// The id of the track in tracks (MpvCore track entries: {id, title, lang, external, ...}) that is the same as pref:
// same language when pref has one, else same title; title and external-ness break ties. -1 for off, 0 when none fits
// (leave mpv's pick alone)
int pickTrack(const QVariantList &tracks, const TrackPref &pref);
TrackPref trackPref(const QVariantMap &track);

class SeriesMemory : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxSeries = 500;

    // Empty stateDir: mitemiteStateDir()
    explicit SeriesMemory(QObject *parent = nullptr, const QString &stateDir = {});

    QString filePath() const { return m_state.path(); }
    // The folder a video's memory is kept under
    static QString seriesKey(const QString &videoPath);
    SeriesPrefs prefs(const QString &videoPath) const;

    // {audio?, sub?, subDelay?, volume?, speed?}: audio and sub as {off, lang, title, external}; only what was set
    Q_INVOKABLE QVariantMap recall(const QString &videoPath) const;
    // key: audio | sub (value: the track entry, or null / empty for subtitles off) | subDelay | volume | speed
    Q_INVOKABLE void remember(const QString &videoPath, const QString &key, const QVariant &value);
    // pickTrack for QML: pref as recall() returns it
    Q_INVOKABLE int pickTrack(const QVariantList &tracks, const QVariantMap &pref) const;
    // Drops every series; returns how many there were
    Q_INVOKABLE int forgetAll();

private:
    void reload() const;
    bool save();

    mutable hxui::update::StateFile m_state;
    mutable QHash<QString, SeriesPrefs> m_series;
    mutable bool m_readOnly = false;
};

} // namespace mitemite
