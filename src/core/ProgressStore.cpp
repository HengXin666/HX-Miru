#include "ProgressStore.h"

#include "MpvCore.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace mitemite {

ProgressStore::ProgressStore(const QString &stateDir)
    : m_file((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + QStringLiteral("/progress.json"))
{
    reload();
}

void ProgressStore::reload()
{
    m_items.clear();
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("files")).toObject();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        m_items.insert(
            it.key(),
            WatchProgress{o.value(QStringLiteral("position")).toDouble(),
                          o.value(QStringLiteral("duration")).toDouble(), o.value(QStringLiteral("finished")).toBool(),
                          QDateTime::fromString(o.value(QStringLiteral("updated")).toString(), Qt::ISODate)});
    }
}

bool ProgressStore::save() const
{
    QJsonObject files;
    for (auto it = m_items.begin(); it != m_items.end(); ++it)
        files.insert(it.key(), QJsonObject{{QStringLiteral("position"), it->position},
                                           {QStringLiteral("duration"), it->duration},
                                           {QStringLiteral("finished"), it->finished},
                                           {QStringLiteral("updated"), it->updated.toString(Qt::ISODate)}});
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("files"), files}})
                   .toJson(QJsonDocument::Compact));
    return file.commit();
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
