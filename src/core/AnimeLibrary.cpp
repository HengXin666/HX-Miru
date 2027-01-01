#include "AnimeLibrary.h"

#include "DirScan.h"
#include "EpisodeParser.h"
#include "MediaSniff.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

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
    m_order.clear();
    for (const QString &n : orderEpisodes(names)) {
        const QString path = dir.filePath(n);
        m_order << path;
        if (!m_broken.contains(path) && containerMatches(path))
            m_paths << path;
    }
    rebuildEntries();
}

void AnimeLibrary::rebuildEntries()
{
    m_episodes.clear();
    QSet<double> numbers;
    int numbered = 0;
    for (const QString &path : std::as_const(m_paths)) {
        const QString name = QFileInfo(path).fileName();
        const EpisodeInfo info = parseEpisode(name);
        if (info.parsed()) {
            ++numbered;
            if (!info.special)
                numbers.insert(info.season * 10000.0 + info.episode);
        }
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
    m_series = numbers.size() >= 2 && numbered * 2 >= m_paths.size();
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
    // by the folder's order, so a file that is not an episode itself (broken) still has a next one
    const qsizetype i = m_order.indexOf(QFileInfo(path).absoluteFilePath());
    if (i < 0)
        return {};
    for (qsizetype j = i + 1; j < m_order.size(); ++j)
        if (m_paths.contains(m_order.at(j)))
            return m_order.at(j);
    return {};
}

void AnimeLibrary::markBroken(const QString &path)
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    m_broken.insert(abs);
    if (m_paths.removeAll(abs))
        rebuildEntries();
}

double AnimeLibrary::upNextLead(double duration)
{
    return std::min({20.0, duration * 0.25, std::max(3.0, duration * 0.1)});
}

} // namespace mitemite
