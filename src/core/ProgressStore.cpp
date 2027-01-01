#include "ProgressStore.h"

#include "MpvConfig.h"

#include <QFileInfo>

#include <algorithm>

namespace mitemite {

using hxui::update::StateFile;

namespace {

// v1 had no watched: everything in it counted as 最近播放 by its updated time
constexpr int kSchema = 2;

QString key(const QString &path)
{
    return QFileInfo(path).absoluteFilePath();
}

} // namespace

ProgressStore::ProgressStore(const QString &stateDir)
    : m_state((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + QStringLiteral("/progress.json"), kSchema,
              {QStringLiteral("files")}, QStringLiteral("version"))
{
    reload();
}

void ProgressStore::noteDisk()
{
    const QFileInfo info(m_state.path());
    m_loadedMtime = info.lastModified();
    m_loadedSize = info.exists() ? info.size() : -1;
}

void ProgressStore::reload()
{
    m_items.clear();
    // a broken file is moved aside by load(), so the next save starts over without overwriting it
    const StateFile::Loaded loaded = m_state.load();
    noteDisk();
    m_readOnly = loaded.status == StateFile::Status::Newer;
    if (m_readOnly)
        qWarning("[progress] %s has version %d, newer than this build's %d; read-only", qPrintable(filePath()),
                 loaded.version, kSchema);
    const bool v1 = loaded.status == StateFile::Status::Older && loaded.version < 2;
    m_files = loaded.data.value(QStringLiteral("files")).toObject();
    for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        WatchProgress p{o.value(QStringLiteral("position")).toDouble(), o.value(QStringLiteral("duration")).toDouble(),
                        o.value(QStringLiteral("finished")).toBool(),
                        QDateTime::fromString(o.value(QStringLiteral("updated")).toString(), Qt::ISODateWithMs), {}};
        p.watched = v1 ? p.updated
                       : QDateTime::fromString(o.value(QStringLiteral("watched")).toString(), Qt::ISODateWithMs);
        m_items.insert(it.key(), p);
    }
}

void ProgressStore::syncFromDisk() const
{
    const QFileInfo info(m_state.path());
    if (info.lastModified() != m_loadedMtime || (info.exists() ? info.size() : -1) != m_loadedSize)
        const_cast<ProgressStore *>(this)->reload();
}

bool ProgressStore::save()
{
    if (m_readOnly)
        return false;
    QJsonObject files;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        QJsonObject o = m_files.value(it.key()).toObject();
        o.insert(QStringLiteral("position"), it->position);
        o.insert(QStringLiteral("duration"), it->duration);
        o.insert(QStringLiteral("finished"), it->finished);
        o.insert(QStringLiteral("updated"), it->updated.toString(Qt::ISODateWithMs));
        if (it->watched.isValid())
            o.insert(QStringLiteral("watched"), it->watched.toString(Qt::ISODateWithMs));
        else
            o.remove(QStringLiteral("watched"));
        files.insert(it.key(), o);
    }
    m_files = files;
    const bool ok = m_state.save(QJsonObject{{QStringLiteral("files"), files}});
    noteDisk();
    if (!ok)
        qWarning("[progress] %s", qPrintable(m_state.error()));
    return ok;
}

WatchProgress ProgressStore::get(const QString &path) const
{
    syncFromDisk();
    return m_items.value(key(path));
}

void ProgressStore::update(const QString &path, double position, double duration, bool recordHistory)
{
    reload();
    WatchProgress &p = m_items[key(path)];
    p.position = std::max(0.0, position);
    if (duration > 0)
        p.duration = duration;
    if (p.duration > 0 && (p.position >= p.duration * kFinishedFraction ||
                           p.duration - p.position <= std::min(kFinishedTailSeconds, p.duration * 0.1)))
        p.finished = true;
    // watching again: well back from the end and past the first seconds (a peek at a finished one keeps the mark)
    else if (p.finished && p.duration > 0 && p.position < p.duration * kRewatchFraction &&
             p.position >= std::min(kRewatchSeconds, p.duration * 0.1))
        p.finished = false;
    p.updated = QDateTime::currentDateTimeUtc();
    if (recordHistory)
        p.watched = p.updated;
    save();
}

void ProgressStore::setFinished(const QString &path, bool finished)
{
    reload();
    WatchProgress &p = m_items[key(path)];
    p.finished = finished;
    if (!finished)
        p.position = 0;
    p.updated = QDateTime::currentDateTimeUtc();
    save();
}

void ProgressStore::forget(const QString &path)
{
    reload();
    if (m_items.remove(key(path)))
        save();
}

QList<ProgressStore::Entry> ProgressStore::recent(int limit) const
{
    syncFromDisk();
    QList<Entry> all;
    all.reserve(m_items.size());
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        if (it->watched.isValid())
            all.append({it.key(), it.value()});
    // the path breaks ties: v1 files kept whole seconds
    std::sort(all.begin(), all.end(), [](const Entry &a, const Entry &b) {
        return a.progress.watched != b.progress.watched ? a.progress.watched > b.progress.watched : a.path < b.path;
    });
    if (limit >= 0 && all.size() > limit)
        all.resize(limit);
    return all;
}

QList<HistoryMark> ProgressStore::removeFromHistory(const QStringList &paths)
{
    reload();
    QList<HistoryMark> out;
    for (const QString &path : paths) {
        const auto it = m_items.find(key(path));
        if (it == m_items.end() || !it->watched.isValid())
            continue;
        out.append({it.key(), it->watched});
        it->watched = {};
    }
    if (!out.isEmpty())
        save();
    return out;
}

QList<HistoryMark> ProgressStore::clearHistory()
{
    QStringList all;
    for (const Entry &e : recent(-1))
        all.append(e.path);
    return removeFromHistory(all);
}

void ProgressStore::restoreHistory(const QList<HistoryMark> &marks)
{
    if (marks.isEmpty())
        return;
    reload();
    for (const HistoryMark &m : marks) {
        WatchProgress &p = m_items[key(m.path)]; // gone meanwhile (its resume was cleared): back as a bare entry
        if (!p.updated.isValid())
            p.updated = m.watched;
        p.watched = m.watched;
    }
    save();
}

int ProgressStore::forgetAll()
{
    reload();
    const int n = int(m_items.size());
    m_items.clear();
    if (n)
        save();
    return n;
}

} // namespace mitemite
