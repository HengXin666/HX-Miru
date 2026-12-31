#include "ProgressStore.h"

#include "MpvConfig.h"

#include <QFileInfo>

#include <algorithm>

namespace mitemite {

using hxui::update::StateFile;

namespace {

constexpr int kSchema = 1;

} // namespace

ProgressStore::ProgressStore(const QString &stateDir)
    : m_state((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + QStringLiteral("/progress.json"), kSchema,
              {QStringLiteral("files")}, QStringLiteral("version"))
{
    reload();
}

void ProgressStore::reload()
{
    m_items.clear();
    // a broken file is moved aside by load(), so the next save starts over without overwriting it
    const StateFile::Loaded loaded = m_state.load();
    m_readOnly = loaded.status == StateFile::Status::Newer;
    if (m_readOnly)
        qWarning("[progress] %s has version %d, newer than this build's %d; read-only", qPrintable(filePath()),
                 loaded.version, kSchema);
    m_files = loaded.data.value(QStringLiteral("files")).toObject();
    for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        m_items.insert(
            it.key(),
            WatchProgress{o.value(QStringLiteral("position")).toDouble(),
                          o.value(QStringLiteral("duration")).toDouble(), o.value(QStringLiteral("finished")).toBool(),
                          QDateTime::fromString(o.value(QStringLiteral("updated")).toString(), Qt::ISODate)});
    }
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
        o.insert(QStringLiteral("updated"), it->updated.toString(Qt::ISODate));
        files.insert(it.key(), o);
    }
    m_files = files;
    if (!m_state.save(QJsonObject{{QStringLiteral("files"), files}})) {
        qWarning("[progress] %s", qPrintable(m_state.error()));
        return false;
    }
    return true;
}

WatchProgress ProgressStore::get(const QString &path) const
{
    return m_items.value(QFileInfo(path).absoluteFilePath());
}

void ProgressStore::update(const QString &path, double position, double duration)
{
    WatchProgress &p = m_items[QFileInfo(path).absoluteFilePath()];
    p.position = std::max(0.0, position);
    if (duration > 0)
        p.duration = duration;
    if (p.duration > 0 && (p.position >= p.duration * kFinishedFraction ||
                           p.duration - p.position <= std::min(kFinishedTailSeconds, p.duration * 0.1)))
        p.finished = true;
    p.updated = QDateTime::currentDateTimeUtc();
    save();
}

void ProgressStore::setFinished(const QString &path, bool finished)
{
    WatchProgress &p = m_items[QFileInfo(path).absoluteFilePath()];
    p.finished = finished;
    if (!finished)
        p.position = 0;
    p.updated = QDateTime::currentDateTimeUtc();
    save();
}

void ProgressStore::forget(const QString &path)
{
    if (m_items.remove(QFileInfo(path).absoluteFilePath()))
        save();
}

QList<ProgressStore::Entry> ProgressStore::recent(int limit) const
{
    QList<Entry> all;
    all.reserve(m_items.size());
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        all.append({it.key(), it.value()});
    // the path breaks ties: progress.json keeps whole seconds
    std::sort(all.begin(), all.end(), [](const Entry &a, const Entry &b) {
        return a.progress.updated != b.progress.updated ? a.progress.updated > b.progress.updated : a.path < b.path;
    });
    if (limit >= 0 && all.size() > limit)
        all.resize(limit);
    return all;
}

} // namespace mitemite
