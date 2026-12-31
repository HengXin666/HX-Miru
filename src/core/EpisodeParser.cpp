#include "EpisodeParser.h"

#include "NaturalSort.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace mitemite {
namespace {

using RE = QRegularExpression;
constexpr auto CI = QRegularExpression::CaseInsensitiveOption;
const QString kCnDigits = QStringLiteral("零〇一二两三四五六七八九十百千");

// Suffix off, underscores as spaces; full-width brackets and digits normalised
QString cleanName(const QString &fileName)
{
    QString s = QFileInfo(fileName).completeBaseName();
    if (s.isEmpty())
        s = fileName;
    s.replace(u'_', u' ').replace(u'【', u'[').replace(u'】', u']').replace(u'（', u'(').replace(u'）', u')');
    for (QChar &c : s)
        if (c.unicode() >= 0xFF10 && c.unicode() <= 0xFF19)
            c = QChar(u'0' + (c.unicode() - 0xFF10));
    return s;
}

double numberOrCn(const QString &text)
{
    bool ok = false;
    const double d = text.toDouble(&ok);
    return ok ? d : double(chineseNumber(text));
}

int seasonOf(const QString &s)
{
    static const RE sNum(QStringLiteral(R"((?<![A-Za-z])S(\d{1,2})(?![\dA-Za-z]))"), CI);
    static const RE word(QStringLiteral(R"(Season\s*(\d{1,2}))"), CI);
    static const RE ordinal(QStringLiteral(R"((\d{1,2})(?:st|nd|rd|th)\s+Season)"), CI);
    static const RE cn(QStringLiteral("第([\\d%1]+)[季期部]").arg(kCnDigits));
    for (const RE *re : {&sNum, &word, &ordinal, &cn}) {
        const auto m = re->match(s);
        if (m.hasMatch()) {
            const int n = int(numberOrCn(m.captured(1)));
            if (n > 0)
                return n;
        }
    }
    return 1;
}

// Common release tags that carry digits but are never the episode
QString stripTags(QString s)
{
    static const RE tags(QStringLiteral(R"(\b(?:\d{3,4}[pi]|\d{3,4}x\d{3,4}|[xh]\.?26[45]|\d{1,2}bit|(?:19|20)\d\d|)"
                                        R"(aac\s?\d\.\d|flac|ddp?\d\.\d|ma10p|hi10p|5\.1|2\.0|v\d)\b)"),
                         CI);
    s.replace(tags, QStringLiteral(" "));
    return s;
}

double lastNumber(const QString &s)
{
    static const RE num(QStringLiteral(R"((?<![\w.])(\d{1,4}(?:\.5)?)(?![\w]))"));
    double found = -1;
    for (auto it = num.globalMatch(s); it.hasNext();)
        found = it.next().captured(1).toDouble();
    return found;
}

// Episode number by the patterns below in order; -1 when none applies
double episodeOf(const QString &s)
{
    static const RE cn(QStringLiteral("第\\s*(\\d+(?:\\.\\d)?|[%1]+)\\s*[话話集回]").arg(kCnDigits));
    static const RE ep(QStringLiteral(R"((?<![A-Za-z])(?:EP|E|Episode)\s?\.?\s?(\d{1,4}(?:\.\d)?)(?![\dA-Za-z]))"), CI);
    static const RE dash(QStringLiteral(R"(\s-\s*(\d{1,4}(?:\.\d)?)(?:v\d+)?(?=$|[\s\[\(.]|END))"), CI);
    static const RE bracket(QStringLiteral(R"(\[(\d{1,4}(?:\.\d)?)(?:v\d+)?(?:\s*END)?\])"), CI);
    if (const auto m = cn.match(s); m.hasMatch())
        return numberOrCn(m.captured(1));
    if (const auto m = ep.match(s); m.hasMatch())
        return m.captured(1).toDouble();
    double found = -1;
    for (auto it = dash.globalMatch(s); it.hasNext();)
        found = it.next().captured(1).toDouble();
    if (found >= 0)
        return found;
    for (auto it = bracket.globalMatch(s); it.hasNext();) {
        const QString n = it.next().captured(1);
        // Four digits from 1900 up are years, not episodes
        if (!(n.size() == 4 && n.toInt() >= 1900))
            return n.toDouble();
    }
    return lastNumber(stripTags(s));
}

} // namespace

int chineseNumber(QStringView text)
{
    if (text.isEmpty())
        return -1;
    int total = 0;
    int section = 0;
    int digit = -1;
    for (QChar c : text) {
        const qsizetype idx = QStringView(kCnDigits).indexOf(c);
        if (idx < 0)
            return -1;
        if (idx <= 1) {
            digit = 0;
        } else if (idx <= 11) {
            static const int values[] = {0, 0, 1, 2, 2, 3, 4, 5, 6, 7, 8, 9};
            digit = values[idx];
        } else {
            static const int units[] = {10, 100, 1000};
            const int unit = units[idx - 12];
            section += (digit < 0 ? 1 : digit) * unit; // 十二 starts with an implied one
            digit = -1;
        }
    }
    total = section + std::max(digit, 0);
    return total;
}

EpisodeInfo parseEpisode(const QString &fileName)
{
    const QString s = cleanName(fileName);
    EpisodeInfo info;
    static const RE sxe(QStringLiteral(R"((?<![A-Za-z])S(\d{1,2})\s?E(\d{1,4}(?:\.\d)?)(?!\d))"), CI);
    if (const auto m = sxe.match(s); m.hasMatch()) {
        info.season = m.captured(1).toInt();
        info.episode = m.captured(2).toDouble();
        return info;
    }
    static const RE special(QStringLiteral(R"((?<![A-Za-z])(?:SP|OVA|OAD|Special)\s?[-.]?\s?(\d{1,3})?(?![A-Za-z]))"),
                            CI);
    const auto sp = special.match(s);
    info.special = sp.hasMatch();
    info.season = seasonOf(s);
    if (info.special) {
        // Number right after the tag wins: "SP02", "OVA 2"
        info.episode = sp.captured(1).isEmpty() ? episodeOf(s.left(sp.capturedStart())) : sp.captured(1).toDouble();
        if (info.episode < 0)
            info.episode = 0;
        return info;
    }
    info.episode = episodeOf(s);
    return info;
}

QStringList orderEpisodes(const QStringList &fileNames)
{
    struct Item
    {
        QString name;
        EpisodeInfo info;
    };
    QList<Item> items;
    items.reserve(fileNames.size());
    for (const QString &n : fileNames)
        items.push_back({n, parseEpisode(n)});
    const NaturalSort natural;
    std::stable_sort(items.begin(), items.end(), [&](const Item &a, const Item &b) {
        if (a.info.parsed() != b.info.parsed())
            return a.info.parsed();
        if (a.info.parsed()) {
            if (a.info.season != b.info.season)
                return a.info.season < b.info.season;
            if (a.info.special != b.info.special)
                return !a.info.special;
            if (a.info.episode != b.info.episode)
                return a.info.episode < b.info.episode;
        }
        return natural.compare(QFileInfo(a.name).fileName(), QFileInfo(b.name).fileName()) < 0;
    });
    QStringList out;
    out.reserve(items.size());
    for (const Item &it : items)
        out << it.name;
    return out;
}

} // namespace mitemite
