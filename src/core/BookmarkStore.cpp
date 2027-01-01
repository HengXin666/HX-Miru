#include "BookmarkStore.h"

#include "MpvConfig.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace mitemite {

using hxui::update::StateFile;

namespace {

constexpr int kSchema = 1;
// a time as list() handed it out, back through QML doubles
constexpr double kSameTime = 1e-3;

QString key(const QString &path)
{
    return QFileInfo(path).absoluteFilePath();
}

} // namespace

BookmarkStore::BookmarkStore(const QString &stateDir)
    : m_state((stateDir.isEmpty() ? mitemiteStateDir() : stateDir) + QStringLiteral("/bookmarks.json"), kSchema,
              {QStringLiteral("files")}, QStringLiteral("version"))
{
    reload();
}

void BookmarkStore::reload()
{
    m_items.clear();
    const StateFile::Loaded loaded = m_state.load();
    m_readOnly = loaded.status == StateFile::Status::Newer;
    const QJsonObject files = loaded.data.value(QStringLiteral("files")).toObject();
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        QList<Bookmark> marks;
        for (const QJsonValue &v : it.value().toArray()) {
            const QJsonObject o = v.toObject();
            const double t = o.value(QStringLiteral("time")).toDouble(-1);
            if (t >= 0)
                marks.append({t, o.value(QStringLiteral("note")).toString(),
                              QDateTime::fromString(o.value(QStringLiteral("created")).toString(), Qt::ISODateWithMs)});
        }
        std::sort(marks.begin(), marks.end(), [](const Bookmark &a, const Bookmark &b) { return a.time < b.time; });
        if (!marks.isEmpty())
            m_items.insert(it.key(), marks);
    }
}

bool BookmarkStore::save()
{
    if (m_readOnly)
        return false;
    QJsonObject files;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        if (it->isEmpty())
            continue;
        QJsonArray marks;
        for (const Bookmark &b : *it) {
            QJsonObject o{{QStringLiteral("time"), b.time}, {QStringLiteral("created"), b.created.toString(Qt::ISODateWithMs)}};
            if (!b.note.isEmpty())
                o.insert(QStringLiteral("note"), b.note);
            marks.append(o);
        }
        files.insert(it.key(), marks);
    }
    const bool ok = m_state.save(QJsonObject{{QStringLiteral("files"), files}});
    if (!ok)
        qWarning("[bookmarks] %s", qPrintable(m_state.error()));
    return ok;
}

QList<Bookmark> BookmarkStore::list(const QString &path)
{
    reload();
    return m_items.value(key(path));
}

bool BookmarkStore::add(const QString &path, double time, const QString &note)
{
    reload();
    if (m_readOnly || time < 0)
        return false;
    QList<Bookmark> &marks = m_items[key(path)];
    if (std::any_of(marks.cbegin(), marks.cend(), [&](const Bookmark &b) { return std::abs(b.time - time) < kSameSeconds; }))
        return false;
    const auto at = std::upper_bound(marks.begin(), marks.end(), time, [](double t, const Bookmark &b) { return t < b.time; });
    marks.insert(at, {time, note.trimmed(), QDateTime::currentDateTimeUtc()});
    return save();
}

bool BookmarkStore::remove(const QString &path, double time)
{
    reload();
    QList<Bookmark> &marks = m_items[key(path)];
    const qsizetype n = marks.removeIf([&](const Bookmark &b) { return std::abs(b.time - time) < kSameTime; });
    return n > 0 && save();
}

bool BookmarkStore::setNote(const QString &path, double time, const QString &note)
{
    reload();
    QList<Bookmark> &marks = m_items[key(path)];
    for (Bookmark &b : marks)
        if (std::abs(b.time - time) < kSameTime) {
            b.note = note.trimmed();
            return save();
        }
    return false;
}

Bookmarks::Bookmarks(QObject *parent, const QString &stateDir)
    : QObject(parent),
      m_store(stateDir)
{
}

void Bookmarks::setPath(const QString &path)
{
    if (path == m_path)
        return;
    m_path = path;
    emit pathChanged();
    refresh();
}

void Bookmarks::refresh()
{
    QVariantList out;
    if (!m_path.isEmpty())
        for (const Bookmark &b : m_store.list(m_path))
            out.append(QVariantMap{{QStringLiteral("time"), b.time}, {QStringLiteral("note"), b.note}});
    m_list = out;
    emit listChanged();
}

bool Bookmarks::add(double time, const QString &note)
{
    const bool ok = !m_path.isEmpty() && m_store.add(m_path, time, note);
    refresh();
    return ok;
}

bool Bookmarks::remove(double time)
{
    const bool ok = !m_path.isEmpty() && m_store.remove(m_path, time);
    refresh();
    return ok;
}

bool Bookmarks::setNote(double time, const QString &note)
{
    const bool ok = !m_path.isEmpty() && m_store.setNote(m_path, time, note);
    refresh();
    return ok;
}

} // namespace mitemite
