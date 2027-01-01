#include "SeriesMemory.h"

#include "ExternalTracks.h"
#include "MpvConfig.h"

#include <QFileInfo>
#include <QJsonObject>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace mitemite {

using hxui::update::StateFile;

namespace {

constexpr int kSchema = 1;

QJsonObject toJson(const TrackPref &p)
{
    if (p.off)
        return {{u"off"_s, true}};
    return {{u"lang"_s, p.lang}, {u"title"_s, p.title}, {u"external"_s, p.external}};
}

TrackPref trackFromJson(const QJsonObject &o)
{
    return {o.value(u"off"_s).toBool(), o.value(u"lang"_s).toString(), o.value(u"title"_s).toString(),
            o.value(u"external"_s).toBool()};
}

QVariantMap toVariant(const TrackPref &p)
{
    return toJson(p).toVariantMap();
}

TrackPref subtitlesOff()
{
    TrackPref p;
    p.off = true;
    return p;
}

std::optional<double> number(const QJsonObject &o, const QString &key)
{
    const QJsonValue v = o.value(key);
    return v.isDouble() ? std::optional<double>(v.toDouble()) : std::nullopt;
}

} // namespace

TrackPref trackPref(const QVariantMap &track)
{
    if (track.isEmpty())
        return subtitlesOff();
    const bool isExternal = track.value(u"external"_s).toBool();
    const QString title = track.value(u"title"_s).toString();
    const QString code = track.contains(u"langCode"_s) ? track.value(u"langCode"_s).toString()
                                                      : external::trackLang(track.value(u"lang"_s).toString(), title);
    // an external track's title is its file name, different in every episode: only its language carries over
    return {false, code, isExternal ? QString() : title, isExternal};
}

int pickTrack(const QVariantList &tracks, const TrackPref &pref)
{
    if (pref.off)
        return -1;
    int best = 0;
    int bestScore = -1;
    // an external track without a language tag: the episode's first external track of this kind
    if (pref.external && pref.lang.isEmpty() && pref.title.isEmpty()) {
        for (const QVariant &v : tracks)
            if (v.toMap().value(u"external"_s).toBool())
                return v.toMap().value(u"id"_s).toInt();
        return 0;
    }
    for (const QVariant &v : tracks) {
        const QVariantMap t = v.toMap();
        const TrackPref have = trackPref(t);
        const bool lang = !pref.lang.isEmpty() && have.lang == pref.lang;
        const bool title = !pref.title.isEmpty() && have.title == pref.title;
        if (pref.lang.isEmpty() ? !title : !lang)
            continue;
        const int score = (lang ? 4 : 0) + (title ? 2 : 0) + (have.external == pref.external ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            best = t.value(u"id"_s).toInt();
        }
    }
    return best;
}

SeriesMemory::SeriesMemory(QObject *parent, const QString &stateDir)
    : QObject(parent),
      m_state((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + u"/series.json"_s, kSchema, {u"series"_s},
              u"version"_s)
{
}

QString SeriesMemory::seriesKey(const QString &videoPath)
{
    return QFileInfo(videoPath).absolutePath();
}

void SeriesMemory::reload() const
{
    m_series.clear();
    const StateFile::Loaded loaded = m_state.load();
    m_readOnly = loaded.status == StateFile::Status::Newer;
    const QJsonObject all = loaded.data.value(u"series"_s).toObject();
    for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        SeriesPrefs p;
        if (o.value(u"audio"_s).isObject())
            p.audio = trackFromJson(o.value(u"audio"_s).toObject());
        if (o.value(u"sub"_s).isObject())
            p.sub = trackFromJson(o.value(u"sub"_s).toObject());
        p.subDelay = number(o, u"subDelay"_s);
        p.volume = number(o, u"volume"_s);
        p.speed = number(o, u"speed"_s);
        p.updated = QDateTime::fromString(o.value(u"updated"_s).toString(), Qt::ISODateWithMs);
        m_series.insert(it.key(), p);
    }
}

bool SeriesMemory::save()
{
    if (m_readOnly)
        return false;
    // the oldest series go first past the cap
    if (m_series.size() > kMaxSeries) {
        QList<std::pair<QDateTime, QString>> byAge;
        for (auto it = m_series.cbegin(); it != m_series.cend(); ++it)
            byAge.append({it->updated, it.key()});
        std::sort(byAge.begin(), byAge.end());
        for (qsizetype i = 0; i < byAge.size() - kMaxSeries; ++i)
            m_series.remove(byAge[i].second);
    }
    QJsonObject all;
    for (auto it = m_series.cbegin(); it != m_series.cend(); ++it) {
        QJsonObject o{{u"updated"_s, it->updated.toString(Qt::ISODateWithMs)}};
        if (it->audio)
            o.insert(u"audio"_s, toJson(*it->audio));
        if (it->sub)
            o.insert(u"sub"_s, toJson(*it->sub));
        if (it->subDelay)
            o.insert(u"subDelay"_s, *it->subDelay);
        if (it->volume)
            o.insert(u"volume"_s, *it->volume);
        if (it->speed)
            o.insert(u"speed"_s, *it->speed);
        all.insert(it.key(), o);
    }
    const bool ok = m_state.save(QJsonObject{{u"series"_s, all}});
    if (!ok)
        qWarning("[series] %s", qPrintable(m_state.error()));
    return ok;
}

SeriesPrefs SeriesMemory::prefs(const QString &videoPath) const
{
    if (videoPath.isEmpty())
        return {};
    reload();
    return m_series.value(seriesKey(videoPath));
}

QVariantMap SeriesMemory::recall(const QString &videoPath) const
{
    const SeriesPrefs p = prefs(videoPath);
    QVariantMap out;
    if (p.audio)
        out.insert(u"audio"_s, toVariant(*p.audio));
    if (p.sub)
        out.insert(u"sub"_s, toVariant(*p.sub));
    if (p.subDelay)
        out.insert(u"subDelay"_s, *p.subDelay);
    if (p.volume)
        out.insert(u"volume"_s, *p.volume);
    if (p.speed)
        out.insert(u"speed"_s, *p.speed);
    return out;
}

void SeriesMemory::remember(const QString &videoPath, const QString &key, const QVariant &value)
{
    if (videoPath.isEmpty())
        return;
    reload();
    SeriesPrefs p = m_series.value(seriesKey(videoPath));
    const SeriesPrefs before = p;
    if (key == u"audio") {
        const QVariantMap t = value.toMap();
        if (t.isEmpty())
            return; // audio is never "off"
        p.audio = trackPref(t);
    } else if (key == u"sub") {
        p.sub = trackPref(value.toMap());
    } else if (key == u"subDelay" || key == u"volume" || key == u"speed") {
        bool ok = false;
        const double d = value.toDouble(&ok);
        if (!ok)
            return;
        (key == u"subDelay" ? p.subDelay : key == u"volume" ? p.volume : p.speed) = d;
    } else {
        qWarning("[series] unknown key %s", qPrintable(key));
        return;
    }
    if (p.audio == before.audio && p.sub == before.sub && p.subDelay == before.subDelay && p.volume == before.volume &&
        p.speed == before.speed && m_series.contains(seriesKey(videoPath)))
        return;
    p.updated = QDateTime::currentDateTimeUtc();
    m_series.insert(seriesKey(videoPath), p);
    save();
}

int SeriesMemory::pickTrack(const QVariantList &tracks, const QVariantMap &pref) const
{
    return mitemite::pickTrack(tracks, pref.value(u"off"_s).toBool()
                                           ? subtitlesOff()
                                           : TrackPref{false, pref.value(u"lang"_s).toString(),
                                                       pref.value(u"title"_s).toString(),
                                                       pref.value(u"external"_s).toBool()});
}

int SeriesMemory::forgetAll()
{
    reload();
    const int n = int(m_series.size());
    m_series.clear();
    if (n)
        save();
    return n;
}

} // namespace mitemite
