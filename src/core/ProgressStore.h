// Per-file watch progress and the 最近播放 history in <state>/progress.json, keyed by absolute path
#pragma once

#include "update/state_file.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace mitemite {

struct WatchProgress
{
    double position = 0;
    double duration = 0;
    bool finished = false;
    QDateTime updated;
    QDateTime watched; // when it last entered 最近播放; invalid: not in the history (removed, or not recorded)
};

// A history entry taken out, enough to put it back (撤销)
struct HistoryMark
{
    QString path;
    QDateTime watched;
};

// Every change re-reads the file first and saves at once, so several stores in one process (the player's, the
// recent page's) never write back an entry another one changed. Reads re-read it when it changed on disk.
class ProgressStore
{
public:
    // Within this many seconds of the end, or past this fraction, counts as finished
    static constexpr double kFinishedTailSeconds = 120.0;
    static constexpr double kFinishedFraction = 0.92;
    // A finished file saved back below this fraction, past kRewatchSeconds, is being watched again: not finished
    static constexpr double kRewatchFraction = 0.9;
    static constexpr double kRewatchSeconds = 10.0;

    // Empty stateDir: mitemiteStateDir()
    explicit ProgressStore(const QString &stateDir = {});

    QString filePath() const { return m_state.path(); }
    // progress.json was written by a newer HX-MiteMite: its progress is shown, nothing is written
    bool readOnly() const { return m_readOnly; }
    WatchProgress get(const QString &path) const;
    // Marks finished automatically near the end, and not finished when a finished file is watched again. recordHistory false (不记录历史) keeps the resume position but
    // leaves 最近播放 as it was
    void update(const QString &path, double position, double duration, bool recordHistory = true);
    void setFinished(const QString &path, bool finished);
    void forget(const QString &path);
    struct Entry
    {
        QString path;
        WatchProgress progress;
    };
    // 最近播放: entries with a watched time, newest first, at most limit (-1: all)
    QList<Entry> recent(int limit) const;
    // Takes paths out of 最近播放; their resume position and 已看完 stay. Returns what restoreHistory puts back
    QList<HistoryMark> removeFromHistory(const QStringList &paths);
    QList<HistoryMark> clearHistory();
    void restoreHistory(const QList<HistoryMark> &marks);
    // Drops every entry, resume positions and 已看完 included; returns how many there were
    int forgetAll();
    void reload();

private:
    bool save();
    void syncFromDisk() const;
    void noteDisk();

    hxui::update::StateFile m_state;
    QHash<QString, WatchProgress> m_items;
    // files as last read, so keys of an entry this build does not know are written back
    QJsonObject m_files;
    bool m_readOnly = false;
    QDateTime m_loadedMtime;
    qint64 m_loadedSize = -1;
};

} // namespace mitemite
