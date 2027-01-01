// One anime folder: episodes in watch order, per-file progress, and where to continue. Files that cannot play (their
// first bytes are not their container's, or they failed to open this session) are not episodes
#pragma once

#include "ProgressStore.h"

#include <QObject>
#include <QSet>
#include <QVariantList>

namespace mitemite {

class AnimeLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
    Q_PROPERTY(QString continuePath READ continuePath NOTIFY episodesChanged)
    // The names read as a series (at least two distinct episode numbers, and most files numbered): the player plays
    // on to the next episode only then
    Q_PROPERTY(bool series READ series NOTIFY episodesChanged)

public:
    // Empty stateDir: mitemiteStateDir()
    explicit AnimeLibrary(QObject *parent = nullptr, const QString &stateDir = {});

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    // [{path, name, episode, season, special, position, duration, finished}] in watch order
    QVariantList episodes() const { return m_episodes; }
    QStringList episodePaths() const { return m_paths; }
    // First episode not finished, else the first one
    QString continuePath() const;
    bool series() const { return m_series; }

    Q_INVOKABLE void rescan();
    // Call while playing (every few seconds) and on stop; recordHistory false (不记录历史) keeps it out of 最近播放
    Q_INVOKABLE void saveProgress(const QString &path, double position, double duration, bool recordHistory = true);
    Q_INVOKABLE void markFinished(const QString &path, bool finished = true);
    Q_INVOKABLE double resumePosition(const QString &path) const;
    // The episode after path in the folder's order, also for a path that is no episode (a broken file)
    Q_INVOKABLE QString nextEpisode(const QString &path) const;
    // It failed to open: out of the list until the folder is opened again in a new session
    Q_INVOKABLE void markBroken(const QString &path);
    // How long before the end 即将播放 shows: a tenth of the episode, at least 3 s and at most 20 s, and never more
    // than a quarter of a short clip
    Q_INVOKABLE static double upNextLead(double duration);

signals:
    void folderChanged();
    void episodesChanged();

private:
    void rebuildEntries();

    QString m_folder;
    QStringList m_paths;
    QStringList m_order; // every video of the folder in watch order, broken ones included
    QVariantList m_episodes;
    QSet<QString> m_broken;
    bool m_series = false;
    ProgressStore m_store;
};

} // namespace mitemite
