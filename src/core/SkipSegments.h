// 跳过片头片尾: intro / outro ranges of an episode, from its chapter names (OP, ED, Opening, 片头 ...) or, when it
// has none, from ranges marked once per show and reused at the same offsets by its other episodes. What to do on
// entering one is a mode per kind, as in Jellyfin's media segments: skip, ask (a 跳过片头 button) or nothing.
#pragma once

#include "ChapterNav.h"
#include "update/state_file.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace mitemite {

enum class SkipKind { None, Intro, Outro };
enum class SkipMode { Skip, Ask, Off };

// Intro for OP / NCOP / OP2 / Opening / Intro / 片头 / オープニング, Outro for ED / Ending / Outro / Credits / 片尾 /
// エンディング; whole words only (not "Operation", "Edited", "Introduction")
SkipKind classifyChapter(const QString &title);

struct SkipSegment
{
    SkipKind kind = SkipKind::None;
    double start = 0;
    double end = 0; // [start, end)
    bool marked = false; // from the show's marks, not the file's chapters
};

// One segment per run of consecutive chapters of the same kind; a chapter ends where the next starts (the last at
// duration)
QList<SkipSegment> chapterSegments(const QList<Chapter> &chapters, double duration);

// A show's marks. The intro is kept as seconds from the start, the outro as seconds before the end, so episodes of
// another length still find their ED. -1: not marked
struct SeriesMarks
{
    double introStart = -1;
    double introEnd = -1;
    double outroStartBack = -1;
    double outroEndBack = -1;
    bool hasIntro() const { return introStart >= 0 && introEnd > introStart; }
    bool hasOutro() const { return outroStartBack > outroEndBack && outroEndBack >= 0; }
    bool empty() const { return !hasIntro() && !hasOutro(); }
};

enum class MarkEdge { IntroStart, IntroEnd, OutroStart, OutroEnd };

// Sets one edge at position; an edge whose partner is missing or on the wrong side gets it kDefaultSpan away
SeriesMarks applyMark(SeriesMarks marks, MarkEdge edge, double position, double duration);
constexpr double kDefaultSpan = 90.0; // a TV anime OP / ED is 89-90 s

// The marks laid on an episode of this duration, clipped to it
QList<SkipSegment> markedSegments(const SeriesMarks &marks, double duration);

// Chapters win per kind: a show's intro mark applies only when the file has no intro chapter, and so on
QList<SkipSegment> episodeSegments(const QList<Chapter> &chapters, const SeriesMarks &marks, double duration);

// Index of the segment holding position, or -1
int segmentAt(const QList<SkipSegment> &segments, double position);

// Playback (not a seek) carried position into the segment since the previous reading: 自动跳过 acts then only, so
// seeking back into an OP to rewatch it is left alone. previous < 0: the file just started
bool enteredByPlayback(double previous, double position, const SkipSegment &segment);
constexpr double kPlaybackStep = 2.0; // position readings come many times a second; more than this is a seek

QString skipKindName(SkipKind kind);
QString skipModeName(SkipMode mode);
SkipMode parseSkipMode(const QString &name); // unknown: Ask

// The modes (settings, [skip] of hx-mitemite.ini in the config dir) and every show's marks
// (<state>/skip-marks.json, keyed by the show's folder). QML singleton SkipStore; one per process
class SkipStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString introMode READ introMode WRITE setIntroMode NOTIFY modesChanged)
    Q_PROPERTY(QString outroMode READ outroMode WRITE setOutroMode NOTIFY modesChanged)

public:
    // Empty settingsFile / stateDir: mitemiteConfigDir()/hx-mitemite.ini, mitemiteStateDir()
    explicit SkipStore(QObject *parent = nullptr, const QString &settingsFile = {}, const QString &stateDir = {});

    QString introMode() const { return skipModeName(mode(SkipKind::Intro)); }
    QString outroMode() const { return skipModeName(mode(SkipKind::Outro)); }
    void setIntroMode(const QString &mode) { setMode(SkipKind::Intro, parseSkipMode(mode)); }
    void setOutroMode(const QString &mode) { setMode(SkipKind::Outro, parseSkipMode(mode)); }
    SkipMode mode(SkipKind kind) const;
    void setMode(SkipKind kind, SkipMode mode);

    SeriesMarks marks(const QString &folder) const;
    void setMarks(const QString &folder, const SeriesMarks &marks); // empty marks forget the show
    QString marksFile() const { return m_state.path(); }

signals:
    void modesChanged();
    void marksChanged(const QString &folder);

private:
    void load();
    void save();

    QSettings m_settings;
    hxui::update::StateFile m_state;
    QHash<QString, SeriesMarks> m_marks;
    bool m_readOnly = false;
};

SkipStore *sharedSkipStore();

// QML SkipPlanner: an episode's segments and where playback is among them.
//   SkipPlanner { path: pane.path; chapters: mpv.chapters; duration: mpv.duration; position: mpv.position
//                 onAutoSkip: s => mpv.seek(s.end) }
// current is the segment at position ({} outside any): { kind: "intro" | "outro", start, end, marked, mode }.
// autoSkip fires once when playback enters a segment whose kind is set to skip.
class SkipPlanner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY inputChanged)
    Q_PROPERTY(QVariantList chapters READ chapters WRITE setChapters NOTIFY inputChanged)
    Q_PROPERTY(double duration READ duration WRITE setDuration NOTIFY inputChanged)
    Q_PROPERTY(double position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(QVariantList segments READ segmentList NOTIFY segmentsChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool hasMarks READ hasMarks NOTIFY segmentsChanged)

public:
    explicit SkipPlanner(QObject *parent = nullptr, SkipStore *store = nullptr);

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QVariantList chapters() const { return m_chapterList; }
    void setChapters(const QVariantList &chapters);
    double duration() const { return m_duration; }
    void setDuration(double duration);
    double position() const { return m_position; }
    void setPosition(double position);
    QVariantList segmentList() const;
    QVariantMap current() const;
    bool hasMarks() const;
    QList<SkipSegment> segments() const { return m_segments; }

    // edge: "introStart" | "introEnd" | "outroStart" | "outroEnd"; marks the show at the current position
    Q_INVOKABLE void mark(const QString &edge);
    Q_INVOKABLE void clearMarks();

signals:
    void inputChanged();
    void positionChanged();
    void segmentsChanged();
    void currentChanged();
    void autoSkip(const QVariantMap &segment);

private:
    QString folder() const;
    void rebuild();
    QVariantMap toMap(const SkipSegment &s) const;

    SkipStore *m_store;
    QString m_path;
    QVariantList m_chapterList;
    double m_duration = 0;
    double m_position = 0;
    double m_previous = -1; // the reading before position; -1 right after a new file
    QList<SkipSegment> m_segments;
    int m_current = -1;
};

} // namespace mitemite
