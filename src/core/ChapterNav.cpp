#include "ChapterNav.h"

#include <algorithm>

namespace mitemite {

namespace {

// a seek lands a little before or after the chapter start; this much counts as "at" it
constexpr double kAtStart = 0.25;

} // namespace

QList<Chapter> parseChapters(const QVariantList &chapterList)
{
    QList<Chapter> out;
    for (const QVariant &v : chapterList) {
        const QVariantMap m = v.toMap();
        bool ok = false;
        const double t = m.value(QStringLiteral("time")).toDouble(&ok);
        if (ok)
            out.append({t, m.value(QStringLiteral("title")).toString()});
    }
    std::stable_sort(out.begin(), out.end(), [](const Chapter &a, const Chapter &b) { return a.time < b.time; });
    return out;
}

ChapterJump chapterTarget(const QList<Chapter> &chapters, double position, int dir)
{
    int current = -1;
    for (int i = 0; i < chapters.size() && chapters[i].time <= position + kAtStart; ++i)
        current = i;
    int to = -1;
    if (dir > 0)
        to = current + 1 < chapters.size() ? current + 1 : -1;
    else if (current >= 0)
        to = position - chapters[current].time > kRestartSeconds ? current : current - 1;
    if (to < 0)
        return {};
    return {to, chapters[to].time, chapters[to].title};
}

QVariantMap ChapterNav::target(const QVariantList &chapterList, double position, int dir) const
{
    const QList<Chapter> chapters = parseChapters(chapterList);
    const ChapterJump j = chapterTarget(chapters, position, dir);
    return {{QStringLiteral("index"), j.index},
            {QStringLiteral("time"), j.time},
            {QStringLiteral("title"), j.title},
            {QStringLiteral("count"), int(chapters.size())}};
}

} // namespace mitemite
