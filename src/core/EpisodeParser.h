// Episode and season numbers from anime file names: [Group] Title - 01 [1080p], S01E01, 第01话, EP01 ...
#pragma once

#include <QString>
#include <QStringList>

namespace mitemite {

struct EpisodeInfo
{
    double episode = -1; // -1 when no number was found; 7.5 for recap episodes
    int season = 1;
    bool special = false; // SP, OVA, OAD
    bool parsed() const { return episode >= 0; }
};

EpisodeInfo parseEpisode(const QString &fileName);

// Chinese numerals up to 9999 (十二, 二十五, 一百零八); -1 when not a numeral
int chineseNumber(QStringView text);

// Season, then regular before specials, then episode; names that do not parse follow in natural order
QStringList orderEpisodes(const QStringList &fileNames);

} // namespace mitemite
