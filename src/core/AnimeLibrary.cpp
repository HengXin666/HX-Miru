#include "AnimeLibrary.h"

#include "DirScan.h"
#include "EpisodeParser.h"

#include <QDir>
#include <QFileInfo>

namespace mitemite {

AnimeLibrary::AnimeLibrary(QObject *parent, const QString &stateDir) : QObject(parent), m_store(stateDir)
{
}

void AnimeLibrary::setFolder(const QString &folder)
{
    const QString clean = folder.isEmpty() ? QString() : QDir(folder).absolutePath();
    if (clean == m_folder)
        return;
    m_folder = clean;
    emit folderChanged();
    rescan();
}

void AnimeLibrary::rescan()
{
    QStringList names;
    if (!m_folder.isEmpty()) {
        for (const DirEntry &e : scanDirectory(m_folder, {}))
            if (e.kind == MediaKind::Video)
                names << e.name;
    }
    const QDir dir(m_folder);
    m_paths.clear();
    for (const QString &n : orderEpisodes(names))
        m_paths << dir.filePath(n);
    rebuildEntries();
}

void AnimeLibrary::rebuildEntries()
{
    m_episodes.clear();
    for (const QString &path : std::as_const(m_paths)) {
        const QString name = QFileInfo(path).fileName();
        const EpisodeInfo info = parseEpisode(name);
        const WatchProgress p = m_store.get(path);
        m_episodes.append(QVariantMap{{QStringLiteral("path"), path},
                                      {QStringLiteral("name"), name},
                                      {QStringLiteral("episode"), info.episode},
                                      {QStringLiteral("season"), info.season},
                                      {QStringLiteral("special"), info.special},
                                      {QStringLiteral("position"), p.position},
                                      {QStringLiteral("duration"), p.duration},
                                      {QStringLiteral("finished"), p.finished}});
    }
    emit episodesChanged();
}

QString AnimeLibrary::continuePath() const
{
    for (const QString &path : m_paths)
        if (!m_store.get(path).finished)
            return path;
    return m_paths.isEmpty() ? QString() : m_paths.first();
}

void AnimeLibrary::saveProgress(const QString &path, double position, double duration, bool recordHistory)
{
    const bool wasFinished = m_store.get(path).finished;
    m_store.update(path, position, duration, recordHistory);
    // The list is rebuilt only when what it shows as done changes, not on every periodic save
    if (m_store.get(path).finished != wasFinished && m_paths.contains(QFileInfo(path).absoluteFilePath()))
        rebuildEntries();
}

void AnimeLibrary::markFinished(const QString &path, bool finished)
{
    m_store.setFinished(path, finished);
    rebuildEntries();
}

double AnimeLibrary::resumePosition(const QString &path) const
{
    const WatchProgress p = m_store.get(path);
    return p.finished ? 0.0 : p.position;
}

QString AnimeLibrary::nextEpisode(const QString &path) const
{
    const qsizetype i = m_paths.indexOf(QFileInfo(path).absoluteFilePath());
    return i >= 0 && i + 1 < m_paths.size() ? m_paths.at(i + 1) : QString();
}

} // namespace mitemite
