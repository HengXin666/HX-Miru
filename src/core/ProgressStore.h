// Per-file watch progress in <state>/progress.json, keyed by absolute path
#pragma once

#include "update/state_file.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace mitemite {

struct WatchProgress
{
    double position = 0;
    double duration = 0;
    bool finished = false;
    QDateTime updated;
};

class ProgressStore
{
public:
    // Within this many seconds of the end, or past this fraction, counts as finished
    static constexpr double kFinishedTailSeconds = 120.0;
    static constexpr double kFinishedFraction = 0.92;

    // Empty stateDir: mitemiteStateDir()
    explicit ProgressStore(const QString &stateDir = {});

    QString filePath() const { return m_state.path(); }
    // progress.json was written by a newer HX-MiteMite: its progress is shown, nothing is written
    bool readOnly() const { return m_readOnly; }
    WatchProgress get(const QString &path) const;
    // Marks finished automatically near the end; saves at once
    void update(const QString &path, double position, double duration);
    void setFinished(const QString &path, bool finished);
    void forget(const QString &path);
    struct Entry
    {
        QString path;
        WatchProgress progress;
    };
    // Newest first by updated, at most limit
    QList<Entry> recent(int limit) const;
    void reload();

private:
    bool save();

    hxui::update::StateFile m_state;
    QHash<QString, WatchProgress> m_items;
    // files as last read, so keys of an entry this build does not know are written back
    QJsonObject m_files;
    bool m_readOnly = false;
};

} // namespace mitemite
