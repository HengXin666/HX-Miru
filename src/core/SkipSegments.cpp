#include "SkipSegments.h"

#include "MpvConfig.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace mitemite {

using hxui::update::StateFile;

namespace {

constexpr int kSchema = 1;

// Latin letters and digits may not touch a short tag (so "Top" and "Edited" stay out), anything else may:
// "ノンクレジットOP", "[ED]", "OP「...」"
const QRegularExpression &introPattern()
{
    static const QRegularExpression re(
        QStringLiteral("(?<![A-Za-z0-9])(?:NC)?OP(?:\\s*\\d+)?(?![A-Za-z])|(?<![A-Za-z])(?:opening|intro)(?![A-Za-z])"
                       "|片头|片頭|オープニング"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

const QRegularExpression &outroPattern()
{
    static const QRegularExpression re(
        QStringLiteral("(?<![A-Za-z0-9])(?:NC)?ED(?:\\s*\\d+)?(?![A-Za-z])"
                       "|(?<![A-Za-z])(?:ending|outro|credits|staff\\s*roll)(?![A-Za-z])|片尾|エンディング|スタッフロール"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

QString modeKey(SkipKind kind)
{
    return kind == SkipKind::Outro ? QStringLiteral("skip/outroMode") : QStringLiteral("skip/introMode");
}

QJsonObject marksToJson(const SeriesMarks &m)
{
    QJsonObject o;
    if (m.hasIntro()) {
        o.insert(QStringLiteral("introStart"), m.introStart);
        o.insert(QStringLiteral("introEnd"), m.introEnd);
    }
    if (m.hasOutro()) {
        o.insert(QStringLiteral("outroStartBack"), m.outroStartBack);
        o.insert(QStringLiteral("outroEndBack"), m.outroEndBack);
    }
    return o;
}

SeriesMarks marksFromJson(const QJsonObject &o)
{
    auto num = [&o](const char *k) { return o.value(QLatin1StringView(k)).toDouble(-1); };
    return {num("introStart"), num("introEnd"), num("outroStartBack"), num("outroEndBack")};
}

} // namespace

SkipKind classifyChapter(const QString &title)
{
    if (introPattern().match(title).hasMatch())
        return SkipKind::Intro;
    if (outroPattern().match(title).hasMatch())
        return SkipKind::Outro;
    return SkipKind::None;
}

QList<SkipSegment> chapterSegments(const QList<Chapter> &chapters, double duration)
{
    QList<SkipSegment> out;
    for (qsizetype i = 0; i < chapters.size(); ++i) {
        const SkipKind kind = classifyChapter(chapters[i].title);
        const double end = i + 1 < chapters.size() ? chapters[i + 1].time : duration;
        if (kind == SkipKind::None || end <= chapters[i].time)
            continue;
        if (!out.isEmpty() && out.last().kind == kind && out.last().end >= chapters[i].time)
            out.last().end = end;
        else
            out.append({kind, chapters[i].time, end, false});
    }
    return out;
}

SeriesMarks applyMark(SeriesMarks m, MarkEdge edge, double position, double duration)
{
    const double pos = std::clamp(position, 0.0, std::max(0.0, duration));
    switch (edge) {
    case MarkEdge::IntroStart:
        m.introStart = pos;
        if (m.introEnd <= pos)
            m.introEnd = std::min(duration, pos + kDefaultSpan);
        break;
    case MarkEdge::IntroEnd:
        m.introEnd = pos;
        if (m.introStart < 0 || m.introStart >= pos)
            m.introStart = std::max(0.0, pos - kDefaultSpan);
        break;
    case MarkEdge::OutroStart:
        m.outroStartBack = duration - pos;
        if (m.outroEndBack < 0 || m.outroEndBack >= m.outroStartBack)
            m.outroEndBack = std::max(0.0, m.outroStartBack - kDefaultSpan);
        break;
    case MarkEdge::OutroEnd:
        m.outroEndBack = duration - pos;
        if (m.outroStartBack <= m.outroEndBack)
            m.outroStartBack = std::min(duration, m.outroEndBack + kDefaultSpan);
        break;
    }
    return m;
}

QList<SkipSegment> markedSegments(const SeriesMarks &m, double duration)
{
    QList<SkipSegment> out;
    if (duration <= 0)
        return out;
    if (m.hasIntro() && m.introStart < duration)
        out.append({SkipKind::Intro, m.introStart, std::min(m.introEnd, duration), true});
    if (m.hasOutro() && m.outroStartBack <= duration)
        out.append({SkipKind::Outro, std::max(0.0, duration - m.outroStartBack), duration - m.outroEndBack, true});
    return out;
}

QList<SkipSegment> episodeSegments(const QList<Chapter> &chapters, const SeriesMarks &marks, double duration)
{
    QList<SkipSegment> out = chapterSegments(chapters, duration);
    const QList<SkipSegment> fromChapters = out;
    for (const SkipSegment &s : markedSegments(marks, duration))
        if (std::none_of(fromChapters.begin(), fromChapters.end(), [&s](const SkipSegment &c) { return c.kind == s.kind; }))
            out.append(s);
    std::sort(out.begin(), out.end(), [](const SkipSegment &a, const SkipSegment &b) { return a.start < b.start; });
    return out;
}

int segmentAt(const QList<SkipSegment> &segments, double position)
{
    for (qsizetype i = 0; i < segments.size(); ++i)
        if (position >= segments[i].start && position < segments[i].end)
            return int(i);
    return -1;
}

bool enteredByPlayback(double previous, double position, const SkipSegment &s)
{
    if (position < s.start || position >= s.end)
        return false;
    if (previous < 0) // a new file starting inside it: at its very beginning only, not on a resume
        return position - s.start < kPlaybackStep;
    return previous < s.start && position - previous < kPlaybackStep;
}

QString skipKindName(SkipKind kind)
{
    return kind == SkipKind::Intro ? QStringLiteral("intro") : kind == SkipKind::Outro ? QStringLiteral("outro") : QString();
}

QString skipModeName(SkipMode mode)
{
    return mode == SkipMode::Skip ? QStringLiteral("skip") : mode == SkipMode::Off ? QStringLiteral("off") : QStringLiteral("ask");
}

SkipMode parseSkipMode(const QString &name)
{
    return name == u"skip" ? SkipMode::Skip : name == u"off" ? SkipMode::Off : SkipMode::Ask;
}

// ---- SkipStore ----

SkipStore::SkipStore(QObject *parent, const QString &settingsFile, const QString &stateDir)
    : QObject(parent),
      m_settings(settingsFile.isEmpty() ? mitemiteConfigDir() + QStringLiteral("/hx-mitemite.ini") : settingsFile,
                 QSettings::IniFormat),
      m_state((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + QStringLiteral("/skip-marks.json"), kSchema,
              {QStringLiteral("series")}, QStringLiteral("version"))
{
    load();
}

SkipMode SkipStore::mode(SkipKind kind) const
{
    return parseSkipMode(m_settings.value(modeKey(kind), QStringLiteral("ask")).toString());
}

void SkipStore::setMode(SkipKind kind, SkipMode mode)
{
    if (kind == SkipKind::None || mode == this->mode(kind))
        return;
    m_settings.setValue(modeKey(kind), skipModeName(mode));
    emit modesChanged();
}

void SkipStore::load()
{
    m_marks.clear();
    const StateFile::Loaded loaded = m_state.load();
    m_readOnly = loaded.status == StateFile::Status::Newer;
    const QJsonObject series = loaded.data.value(QStringLiteral("series")).toObject();
    for (auto it = series.constBegin(); it != series.constEnd(); ++it)
        m_marks.insert(it.key(), marksFromJson(it.value().toObject()));
}

void SkipStore::save()
{
    if (m_readOnly)
        return;
    QJsonObject series;
    for (auto it = m_marks.cbegin(); it != m_marks.cend(); ++it)
        series.insert(it.key(), marksToJson(*it));
    if (!m_state.save({{QStringLiteral("series"), series}}))
        qWarning("[skip] %s: %s", qPrintable(m_state.path()), qPrintable(m_state.error()));
}

SeriesMarks SkipStore::marks(const QString &folder) const
{
    return m_marks.value(QFileInfo(folder).absoluteFilePath());
}

void SkipStore::setMarks(const QString &folder, const SeriesMarks &marks)
{
    const QString key = QFileInfo(folder).absoluteFilePath();
    if (marks.empty())
        m_marks.remove(key);
    else
        m_marks.insert(key, marks);
    save();
    emit marksChanged(key);
}

SkipStore *sharedSkipStore()
{
    static SkipStore *s = new SkipStore(QCoreApplication::instance());
    return s;
}

// ---- SkipPlanner ----

SkipPlanner::SkipPlanner(QObject *parent, SkipStore *store)
    : QObject(parent), m_store(store ? store : sharedSkipStore())
{
    connect(m_store, &SkipStore::modesChanged, this, &SkipPlanner::currentChanged);
    connect(m_store, &SkipStore::marksChanged, this, [this](const QString &f) {
        if (f == folder())
            rebuild();
    });
}

QString SkipPlanner::folder() const
{
    return m_path.isEmpty() ? QString() : QFileInfo(m_path).absolutePath();
}

void SkipPlanner::setPath(const QString &path)
{
    if (path == m_path)
        return;
    m_path = path;
    m_previous = -1;
    emit inputChanged();
    rebuild();
}

void SkipPlanner::setChapters(const QVariantList &chapters)
{
    if (chapters == m_chapterList)
        return;
    m_chapterList = chapters;
    emit inputChanged();
    rebuild();
}

void SkipPlanner::setDuration(double duration)
{
    if (qFuzzyCompare(duration + 1, m_duration + 1))
        return;
    m_duration = duration;
    m_previous = -1; // a new file's duration arrives before its first position
    emit inputChanged();
    rebuild();
}

void SkipPlanner::setPosition(double position)
{
    if (position == m_position)
        return;
    const double previous = m_previous;
    m_previous = m_position = position;
    emit positionChanged();
    const int at = segmentAt(m_segments, position);
    if (at != m_current) {
        m_current = at;
        emit currentChanged();
    }
    if (at >= 0 && m_duration > 0 && m_store->mode(m_segments[at].kind) == SkipMode::Skip
        && enteredByPlayback(previous, position, m_segments[at]))
        emit autoSkip(toMap(m_segments[at]));
}

void SkipPlanner::rebuild()
{
    const QString f = folder();
    m_segments = m_duration > 0 ? episodeSegments(parseChapters(m_chapterList), f.isEmpty() ? SeriesMarks{} : m_store->marks(f), m_duration)
                                : QList<SkipSegment>{};
    emit segmentsChanged();
    m_current = segmentAt(m_segments, m_position);
    emit currentChanged();
}

QVariantMap SkipPlanner::toMap(const SkipSegment &s) const
{
    return {{QStringLiteral("kind"), skipKindName(s.kind)},
            {QStringLiteral("start"), s.start},
            {QStringLiteral("end"), s.end},
            {QStringLiteral("marked"), s.marked},
            {QStringLiteral("mode"), skipModeName(m_store->mode(s.kind))}};
}

QVariantList SkipPlanner::segmentList() const
{
    QVariantList out;
    for (const SkipSegment &s : m_segments)
        out.append(toMap(s));
    return out;
}

QVariantMap SkipPlanner::current() const
{
    return m_current >= 0 && m_current < m_segments.size() ? toMap(m_segments[m_current]) : QVariantMap{};
}

bool SkipPlanner::hasMarks() const
{
    const QString f = folder();
    return !f.isEmpty() && !m_store->marks(f).empty();
}

void SkipPlanner::mark(const QString &edge)
{
    const QString f = folder();
    if (f.isEmpty() || m_duration <= 0)
        return;
    static const QHash<QString, MarkEdge> edges{{QStringLiteral("introStart"), MarkEdge::IntroStart},
                                                {QStringLiteral("introEnd"), MarkEdge::IntroEnd},
                                                {QStringLiteral("outroStart"), MarkEdge::OutroStart},
                                                {QStringLiteral("outroEnd"), MarkEdge::OutroEnd}};
    const auto it = edges.constFind(edge);
    if (it == edges.cend())
        return;
    m_store->setMarks(f, applyMark(m_store->marks(f), *it, m_position, m_duration));
}

void SkipPlanner::clearMarks()
{
    if (!folder().isEmpty())
        m_store->setMarks(folder(), {});
}

} // namespace mitemite
