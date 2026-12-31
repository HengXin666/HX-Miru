#include "RecentShelf.h"

#include "ImagePipeline.h"
#include "MiteMiteTypes.h"
#include "ProgressStore.h"

#include <QDir>
#include <QFileInfo>

#include <cmath>

namespace mitemite {

RecentShelf::RecentShelf(QObject *parent, const QString &stateDir) : QAbstractListModel(parent), m_stateDir(stateDir)
{
    refresh();
}

void RecentShelf::refresh()
{
    beginResetModel();
    m_items.clear();
    const ProgressStore store(m_stateDir);
    for (const ProgressStore::Entry &e : store.recent(-1)) {
        if (m_items.size() >= kLimit)
            break;
        const QFileInfo fi(e.path);
        if (!fi.isFile())
            continue;
        Item it;
        it.path = e.path;
        it.title = fi.completeBaseName();
        it.folder = fi.absolutePath();
        it.subtitle = fi.dir().dirName();
        it.cover = sharedPipeline()->thumbUrl(e.path);
        const WatchProgress &p = e.progress;
        it.badge = p.finished ? QStringLiteral("已看完")
                   : p.duration > 0 ? QStringLiteral("%1%").arg(int(std::lround(100 * p.position / p.duration)))
                                    : QString();
        m_items.append(it);
    }
    endResetModel();
    emit countChanged();
}

int RecentShelf::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant RecentShelf::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const Item &it = m_items.at(index.row());
    switch (role) {
    case PathRole: return it.path;
    case TitleRole: return it.title;
    case SourceRole: return it.cover;
    case BadgeRole: return it.badge;
    case SubtitleRole: return it.subtitle;
    case FolderRole: return it.folder;
    default: return {};
    }
}

QHash<int, QByteArray> RecentShelf::roleNames() const
{
    return {{PathRole, "path"},   {TitleRole, "title"},       {SourceRole, "source"},
            {BadgeRole, "badge"}, {SubtitleRole, "subtitle"}, {FolderRole, "folder"}};
}

namespace {

QVariantList toVariant(const QList<HistoryMark> &marks)
{
    QVariantList out;
    for (const HistoryMark &m : marks)
        out.append(QVariantMap{{QStringLiteral("path"), m.path},
                               {QStringLiteral("watched"), m.watched.toString(Qt::ISODateWithMs)}});
    return out;
}

} // namespace

QVariantList RecentShelf::remove(const QVariantList &rows)
{
    QStringList paths;
    for (const QVariant &r : rows) {
        const int row = r.toInt();
        if (row >= 0 && row < m_items.size())
            paths.append(m_items.at(row).path);
    }
    ProgressStore store(m_stateDir);
    const QVariantList marks = toVariant(store.removeFromHistory(paths));
    refresh();
    return marks;
}

QVariantList RecentShelf::clear()
{
    ProgressStore store(m_stateDir);
    const QVariantList marks = toVariant(store.clearHistory());
    refresh();
    return marks;
}

void RecentShelf::restore(const QVariantList &marks)
{
    QList<HistoryMark> list;
    for (const QVariant &v : marks) {
        const QVariantMap m = v.toMap();
        const QDateTime when = QDateTime::fromString(m.value(QStringLiteral("watched")).toString(), Qt::ISODateWithMs);
        if (when.isValid() && !m.value(QStringLiteral("path")).toString().isEmpty())
            list.append({m.value(QStringLiteral("path")).toString(), when});
    }
    ProgressStore store(m_stateDir);
    store.restoreHistory(list);
    refresh();
}

QVariantMap RecentShelf::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_items.size())
        return m;
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        m.insert(QString::fromUtf8(it.value()), data(index(row), it.key()));
    return m;
}

} // namespace mitemite
