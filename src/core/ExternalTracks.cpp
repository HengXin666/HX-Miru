#include "ExternalTracks.h"

#include "EpisodeParser.h"
#include "MediaTypes.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace mitemite::external {
namespace {

// One language: its code, the short name used in combined labels (简日双语) and the full one used alone
struct Language
{
    const char *code;
    QStringView shortName;
    QStringView fullName;
    int rank; // subtitle order, lower first
};

constexpr Language kLanguages[] = {
    {"zh-Hans", u"简", u"简体", 0}, {"zh-Hant", u"繁", u"繁体", 1}, {"zh", u"中", u"中文", 2},
    {"ja", u"日", u"日文", 3},      {"en", u"英", u"英文", 4},      {"ko", u"韩", u"韩文", 5},
};

const Language *language(QStringView code)
{
    for (const Language &l : kLanguages)
        if (code == QLatin1StringView(l.code))
            return &l;
    return nullptr;
}

// Tokens release groups use for each language, lower case
const QHash<QString, QString> &tokens()
{
    static const QHash<QString, QString> t = [] {
        QHash<QString, QString> h;
        const auto add = [&h](const char *code, std::initializer_list<QString> words) {
            for (const QString &w : words)
                h.insert(w, QString::fromLatin1(code));
        };
        add("zh-Hans", {u"sc"_s, u"chs"_s, u"gb"_s, u"zhs"_s, u"hans"_s, u"zh-hans"_s, u"zh_hans"_s, u"zh-cn"_s,
                        u"zh_cn"_s, u"zh-sg"_s, u"chi_sim"_s, u"cn"_s, u"简"_s, u"简体"_s, u"简中"_s, u"简体中文"_s});
        add("zh-Hant", {u"tc"_s, u"cht"_s, u"big5"_s, u"zht"_s, u"hant"_s, u"zh-hant"_s, u"zh_hant"_s, u"zh-tw"_s,
                        u"zh_tw"_s, u"zh-hk"_s, u"chi_tra"_s, u"tw"_s, u"繁"_s, u"繁体"_s, u"繁體"_s, u"繁中"_s,
                        u"繁体中文"_s, u"繁體中文"_s});
        add("zh", {u"zh"_s, u"chi"_s, u"zho"_s, u"chn"_s, u"中"_s, u"中文"_s});
        add("ja", {u"jp"_s, u"ja"_s, u"jpn"_s, u"日"_s, u"日文"_s, u"日语"_s, u"日語"_s});
        add("en", {u"en"_s, u"eng"_s, u"英"_s, u"英文"_s, u"英语"_s, u"英語"_s});
        add("ko", {u"ko"_s, u"kor"_s, u"韩"_s, u"韩文"_s, u"韩语"_s});
        return h;
    }();
    return t;
}

// Codes of one tag ("sc", "chs&jp", "简日", "jpsc"), in the order written; empty when any part is not a language
QStringList tagCodes(const QString &tag)
{
    const QString t = tag.trimmed().toLower();
    if (t.isEmpty())
        return {};
    if (const auto it = tokens().constFind(t); it != tokens().cend())
        return {*it};
    QStringList parts = t.split(QRegularExpression(u"[&+_\\-\\s,、]"_s), Qt::SkipEmptyParts);
    if (parts.size() == 1) {
        // glued: 简日, 简繁, jpsc, chsjp, scjp
        parts.clear();
        QString rest = t;
        while (!rest.isEmpty()) {
            bool found = false;
            for (int len = std::min<int>(int(rest.size()), 4); len > 0 && !found; --len)
                if (tokens().contains(rest.left(len)) && (len > 1 || !rest.at(0).isLetter() || rest.at(0).unicode() > 0x7f)) {
                    parts << rest.left(len);
                    rest = rest.mid(len);
                    found = true;
                }
            if (!found)
                return {};
        }
    }
    QStringList codes;
    for (const QString &p : parts) {
        const auto it = tokens().constFind(p);
        if (it == tokens().cend())
            return {};
        if (!codes.contains(*it))
            codes << *it;
    }
    return codes;
}

Lang langOf(const QStringList &codes)
{
    if (codes.isEmpty())
        return {};
    // a Chinese code is the track's language when there is one: 简日双语 is a Chinese subtitle
    QString primary = codes.first();
    for (const QString &c : codes)
        if (c.startsWith(u"zh")) {
            primary = c;
            break;
        }
    if (codes.size() == 1)
        return {primary, language(primary)->fullName.toString()};
    QString label;
    for (const QString &c : codes)
        label += language(c)->shortName;
    return {primary, label + u"双语"_s};
}

QString suffixOf(const QString &name)
{
    const qsizetype dot = name.lastIndexOf(u'.');
    return dot > 0 ? name.sliced(dot + 1).toLower() : QString();
}

struct Parsed
{
    QString base; // lower case, suffix and language tags off, '_' as space
    Lang lang;
};

Parsed parseName(const QString &fileName)
{
    QString stem = fileName;
    if (const qsizetype dot = stem.lastIndexOf(u'.'); dot > 0)
        stem.truncate(dot);
    QStringList codes;
    // trailing dotted tags, last first: x.sc.ass, x.jp.sc.ass, x.zh-Hant.srt
    while (true) {
        const qsizetype dot = stem.lastIndexOf(u'.');
        if (dot <= 0)
            break;
        const QStringList c = tagCodes(stem.sliced(dot + 1));
        if (c.isEmpty())
            break;
        QStringList merged = c;
        for (const QString &code : std::as_const(codes))
            if (!merged.contains(code))
                merged << code;
        codes = merged;
        stem.truncate(dot);
    }
    if (codes.isEmpty()) {
        static const QRegularExpression bracket(u"[\\[【(（]([^\\]】)）]{1,12})[\\]】)）]"_s);
        for (auto it = bracket.globalMatch(fileName); it.hasNext();) {
            const QStringList c = tagCodes(it.next().captured(1));
            if (!c.isEmpty())
                codes = c;
        }
    }
    QString base = stem.toLower();
    base.replace(u'_', u' ');
    return {base.trimmed(), langOf(codes)};
}

QString videoBase(const QString &videoName)
{
    QString b = QFileInfo(videoName).completeBaseName().toLower();
    b.replace(u'_', u' ');
    return b.trimmed();
}

// longer starts with shorter and the next character does not continue a word or number ("title - 1" is not a
// prefix of "title - 10")
bool prefixAtBoundary(const QString &longer, const QString &shorter)
{
    if (shorter.size() < 2 || !longer.startsWith(shorter))
        return false;
    if (longer.size() == shorter.size())
        return true;
    const QChar next = longer.at(shorter.size());
    const QChar last = shorter.back();
    return !(next.isLetterOrNumber() && last.isLetterOrNumber());
}

bool nameMatches(const QString &video, const QString &candidate)
{
    // contains: mpv's fuzzy rule ("[字幕组] Title - 01.ass" for "Title - 01.mkv")
    return prefixAtBoundary(candidate, video) || prefixAtBoundary(video, candidate) ||
           (video.size() >= 4 && candidate.contains(video));
}

struct EpisodeKey
{
    double episode;
    int season;
    bool special;
    bool operator==(const EpisodeKey &) const = default;
};

std::optional<EpisodeKey> episodeOf(const QString &name)
{
    const EpisodeInfo e = parseEpisode(name);
    if (!e.parsed())
        return std::nullopt;
    return EpisodeKey{e.episode, e.season, e.special};
}

// Folder names that hold subtitles or audio next to the videos; a language name also tags their files
const QStringList &trackFolders()
{
    static const QStringList f{u"sub"_s,  u"subs"_s,  u"subtitle"_s, u"subtitles"_s, u"字幕"_s, u"sc"_s,
                               u"tc"_s,   u"chs"_s,   u"cht"_s,      u"简体"_s,      u"繁体"_s, u"audio"_s,
                               u"audios"_s, u"音轨"_s, u"音频"_s};
    return f;
}

} // namespace

QString trackLang(const QString &lang, const QString &title)
{
    static const QHash<QString, QString> iso{{u"jpn"_s, u"ja"_s}, {u"eng"_s, u"en"_s}, {u"kor"_s, u"ko"_s},
                                             {u"chi"_s, u"zh"_s}, {u"zho"_s, u"zh"_s}, {u"japanese"_s, u"ja"_s},
                                             {u"english"_s, u"en"_s}, {u"chinese"_s, u"zh"_s}};
    const QString l = lang.trimmed().toLower();
    QString code = iso.value(l);
    if (code.isEmpty()) {
        const QStringList c = tagCodes(l);
        code = c.size() == 1 ? c.first() : l;
    }
    if (code.isEmpty() || code == u"zh") {
        // the title tells simplified from traditional: 简体中文, 繁體, CHS, [BIG5]
        const QString t = title.toLower();
        static const QRegularExpression hans(u"简|chs|\\bsc\\b|\\bgb\\b|hans|zh-cn"_s);
        static const QRegularExpression hant(u"繁|cht|\\btc\\b|big5|hant|zh-tw|zh-hk"_s);
        const bool s = t.contains(hans), tr = t.contains(hant);
        if (s != tr)
            return s ? u"zh-Hans"_s : u"zh-Hant"_s;
        if (code.isEmpty()) {
            if (t.contains(u"中文"_s) || t.contains(u"chinese"_s)) return u"zh"_s;
            if (t.contains(u"日"_s) || t.contains(u"japanese"_s)) return u"ja"_s;
            if (t.contains(u"english"_s) || t.contains(u"英"_s)) return u"en"_s;
        }
    }
    return code;
}

QString langName(const QString &code)
{
    static const QHash<QString, QString> names{{u"zh-Hans"_s, u"简体中文"_s}, {u"zh-Hant"_s, u"繁体中文"_s},
                                               {u"zh"_s, u"中文"_s},        {u"ja"_s, u"日语"_s},
                                               {u"en"_s, u"英语"_s},        {u"ko"_s, u"韩语"_s}};
    return names.value(code, code);
}

bool isSubtitle(const QString &fileName)
{
    return isSubtitleFile(fileName);
}

bool isAudio(const QString &fileName)
{
    static const QSet<QString> s{u"mka"_s, u"flac"_s, u"aac"_s,  u"ac3"_s, u"eac3"_s, u"dts"_s,
                                 u"opus"_s, u"ogg"_s, u"m4a"_s, u"mp3"_s, u"wav"_s,  u"thd"_s};
    return s.contains(suffixOf(fileName));
}

Lang guessLang(const QString &fileName)
{
    return parseName(QFileInfo(fileName).fileName()).lang;
}

QList<Track> match(const QString &videoName, const QStringList &videos, const QStringList &candidates)
{
    const QString vBase = videoBase(videoName);
    const auto vEpisode = episodeOf(videoName);
    bool episodeUnique = vEpisode.has_value();
    for (const QString &other : videos)
        if (other != videoName && vEpisode && episodeOf(other) == vEpisode)
            episodeUnique = false;
    const bool onlyVideo = videos.size() <= 1;

    struct Hit
    {
        Track track;
        int strength; // 0 name, 1 episode, 2 only video
        QString name;
    };
    QList<Hit> hits;
    const QSet<QString> all(candidates.cbegin(), candidates.cend());
    for (const QString &rel : candidates) {
        const QString fileName = QFileInfo(rel).fileName();
        const bool sub = isSubtitle(fileName);
        if (!sub && !isAudio(fileName))
            continue;
        // VobSub: mpv reads the .sub through its .idx
        if (suffixOf(fileName) == u"sub" && all.contains(rel.chopped(3) + u"idx"_s))
            continue;
        const Parsed p = parseName(fileName);
        int strength = -1;
        if (nameMatches(vBase, p.base)) {
            strength = 0;
        } else if (episodeUnique && episodeOf(p.base + u".x"_s) == vEpisode) {
            // the candidate may be named after another video of the folder ("Title - 01" vs "Title - 01v2")
            bool other = false;
            for (const QString &v : videos)
                if (v != videoName && nameMatches(videoBase(v), p.base))
                    other = true;
            if (!other)
                strength = 1;
        } else if (onlyVideo && sub) {
            strength = 2;
        }
        if (strength < 0)
            continue;
        Lang lang = p.lang;
        if (lang.code.isEmpty() && rel.contains(u'/'))
            lang = langOf(tagCodes(rel.section(u'/', -2, -2)));
        hits.append({{rel, sub ? Kind::Subtitle : Kind::Audio, lang}, strength, fileName.toLower()});
    }
    const auto rank = [](const Hit &h) {
        if (h.track.kind == Kind::Audio)
            return 100;
        const Language *l = language(h.track.lang.code);
        return l ? l->rank : 50;
    };
    std::stable_sort(hits.begin(), hits.end(), [&](const Hit &a, const Hit &b) {
        if (rank(a) != rank(b))
            return rank(a) < rank(b);
        if (a.strength != b.strength)
            return a.strength < b.strength;
        return a.name < b.name;
    });
    QList<Track> out;
    out.reserve(hits.size());
    for (const Hit &h : hits)
        out.append(h.track);
    return out;
}

QList<Track> scan(const QString &videoPath)
{
    const QFileInfo info(videoPath);
    const QDir dir = info.absoluteDir();
    if (!dir.exists())
        return {};
    QStringList videos;
    QStringList candidates;
    const auto entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    for (const QFileInfo &e : entries) {
        const QString name = e.fileName();
        if (e.isDir()) {
            if (!trackFolders().contains(name.toLower()))
                continue;
            for (const QString &f : QDir(e.absoluteFilePath()).entryList(QDir::Files | QDir::Readable))
                if (isSubtitle(f) || isAudio(f))
                    candidates << name + u'/' + f;
        } else if (kindBySuffix(name) == MediaKind::Video) {
            videos << name;
        } else if (isSubtitle(name) || isAudio(name)) {
            candidates << name;
        }
    }
    if (!videos.contains(info.fileName()))
        videos << info.fileName();
    QList<Track> out = match(info.fileName(), videos, candidates);
    for (Track &t : out)
        t.path = dir.absoluteFilePath(t.path);
    return out;
}

} // namespace mitemite::external
