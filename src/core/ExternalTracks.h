// External subtitle and audio files that belong to a video: same folder or a subtitle folder beside it, matched
// by name, by episode number, or by being the folder's only video; language read from .sc / .tc / .chs / [CHS] ...
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace mitemite::external {

enum class Kind { Subtitle, Audio };

struct Lang
{
    QString code;  // zh-Hans, zh-Hant, zh, ja, en, ko; empty when the name carries none
    QString label; // 简体, 繁体, 简日双语, 日文 ...; empty with code
    bool operator==(const Lang &) const = default;
};

struct Track
{
    QString path; // absolute
    Kind kind = Kind::Subtitle;
    Lang lang;
    bool operator==(const Track &) const = default;
};

// The language tags of a subtitle or audio file name: trailing dotted parts (x.sc.ass, x.chs&jp.ass, x.zh-Hant.srt)
// first, then a bracketed tag anywhere ([CHS], [简日])
Lang guessLang(const QString &fileName);

// Language of an embedded or loaded track from its lang tag and title ("chi" + "简体中文" is zh-Hans, "jpn" is ja),
// as a Lang code; the lowercased tag when it is not one this knows
QString trackLang(const QString &lang, const QString &title);

// What a menu shows for a language code: zh-Hans 简体中文, zh 中文, ja 日语, en 英语, ko 韩语; others as given
QString langName(const QString &code);

bool isSubtitle(const QString &fileName);
bool isAudio(const QString &fileName);

// Pure matching over names. videoName: the video's file name; videos: every video file name in its folder (itself
// included); candidates: subtitle and audio files as paths relative to the folder ("x.sc.ass", "Subs/x.ass").
// Returns the candidates that belong to the video, relative as given, subtitles first in language order
// (简体, 繁体, 中文, 日文, 英文, other), then audio.
//   1. name: the candidate without its language tags and suffix contains the video's base name (mpv's
//      sub-auto=fuzzy), or is a prefix of it ending at a word boundary ("Title - 01" for "Title - 01 [1080p]");
//   2. episode: same season and episode number, when no other video in the folder has that number;
//   3. only video: every subtitle when the folder holds a single video.
QList<Track> match(const QString &videoName, const QStringList &videos, const QStringList &candidates);

// Lists the video's folder and its subtitle folders (Subs, 字幕, SC, TC ... one level) and runs match()
QList<Track> scan(const QString &videoPath);

} // namespace mitemite::external
