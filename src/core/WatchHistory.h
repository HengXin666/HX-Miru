// 设置 → 隐私 → 清空播放历史: the history, and on request the resume positions and the videos' thumbnails.
// Only HX-MiteMite's own records go: progress.json entries, files in <state>/watch_later and the freedesktop
// thumbnails named after the history's videos. A video file itself is never touched.
#pragma once

#include "ProgressStore.h"

namespace mitemite {

struct ClearOptions
{
    bool resume = false;     // progress.json positions and 已看完, and mpv's watch_later: next play starts at 0
    bool thumbnails = false; // the history videos' thumbnails (every flavor) and failure marks
};

struct ClearResult
{
    QList<HistoryMark> history; // what restoreHistory puts back, when nothing else was cleared
    int resume = 0;             // progress entries dropped
    int watchLater = 0;         // watch_later files removed
    int thumbnails = 0;         // thumbnail files removed
};

// Empty stateDir: mitemiteStateDir()
ClearResult clearWatchData(const ClearOptions &options, const QString &stateDir = {});

// mpv's watch_later file name for a path: uppercase hex md5 of the path as loaded
QString watchLaterName(const QString &path);

} // namespace mitemite
