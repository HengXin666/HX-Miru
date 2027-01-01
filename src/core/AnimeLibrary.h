// One anime folder: episodes in watch order, per-file progress, and where to continue
#pragma once

#include "ProgressStore.h"

#include <QObject>
#include <QVariantList>

namespace mitemite {

class AnimeLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
    Q_PROPERTY(QString continuePath READ continuePath NOTIFY episodesChanged)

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

    Q_INVOKABLE void rescan();
    // Call while playing (every few seconds) and on stop; recordHistory false (不记录历史) keeps it out of 最近播放
    Q_INVOKABLE void saveProgress(const QString &path, double position, double duration, bool recordHistory = true);
    Q_INVOKABLE void markFinished(const QString &path, bool finished = true);
    Q_INVOKABLE double resumePosition(const QString &path) const;
    Q_INVOKABLE QString nextEpisode(const QString &path) const;

signals:
    void folderChanged();
    void episodesChanged();

private:
    void rebuildEntries();

    QString m_folder;
    QStringList m_paths;
    QVariantList m_episodes;
    ProgressStore m_store;
};

} // namespace mitemite
