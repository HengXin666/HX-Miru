#include "MediaListModel.h"

#include "ImagePipeline.h"
#include "MiteMiteTypes.h"

#include <QFileInfo>

namespace mitemite {

namespace {

QString clock(double seconds)
{
    const int s = int(seconds + 0.5);
    return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'))
                     : QStringLiteral("%1:%2").arg(s / 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

MediaListModel::MediaListModel(QObject *parent) : QSortFilterProxyModel(parent)
{
    connect(this, &QAbstractItemModel::modelReset, this, &MediaListModel::updateHasProgress);
    connect(this, &QAbstractItemModel::layoutChanged, this, &MediaListModel::updateHasProgress);
    connect(this, &QAbstractItemModel::rowsInserted, this, &MediaListModel::updateHasProgress);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &MediaListModel::updateHasProgress);
}

WatchProgress MediaListModel::progressAt(const QModelIndex &index) const
{
    if (!QSortFilterProxyModel::data(index, m_videoRole).toBool())
        return {};
    return m_progress.get(QSortFilterProxyModel::data(index, m_pathRole).toString());
}

void MediaListModel::updateHasProgress()
{
    bool any = false;
    for (int r = 0; r < rowCount() && !any; ++r) {
        const WatchProgress p = progressAt(index(r, 0));
        any = p.finished || p.position > 5;
    }
    if (any != m_hasProgress) {
        m_hasProgress = any;
        emit hasProgressChanged();
    }
}

void MediaListModel::setDirModel(QAbstractItemModel *model)
{
    if (model == sourceModel())
        return;
    m_pathRole = m_nameRole = m_videoRole = m_dirRole = -1;
    if (model) {
        const auto roles = model->roleNames();
        m_pathRole = roles.key("path", -1);
        m_nameRole = roles.key("name", -1);
        m_videoRole = roles.key("isVideo", -1);
        m_dirRole = roles.key("isDir", -1);
    }
    setSourceModel(model);
    emit dirModelChanged();
}

void MediaListModel::setFilesOnly(bool on)
{
    if (on == m_filesOnly)
        return;
    m_filesOnly = on;
    invalidateRowsFilter();
    emit filesOnlyChanged();
}

void MediaListModel::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    // back from the player: the lengths and progress it saved show (read again: two saves can share mtime and size)
    if (on)
        m_progress.reload();
    if (rowCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {SourceRole, BadgeRole, SubtitleRole});
    if (on)
        updateHasProgress();
    emit activeChanged();
}

bool MediaListModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (!m_filesOnly || m_dirRole < 0)
        return true;
    return !sourceModel()->data(sourceModel()->index(sourceRow, 0, sourceParent), m_dirRole).toBool();
}

QVariant MediaListModel::data(const QModelIndex &index, int role) const
{
    switch (role) {
    case SourceRole:
        if (!m_active)
            return QString();
        return sharedPipeline()->thumbUrl(QSortFilterProxyModel::data(index, m_pathRole).toString());
    case TitleRole: return QSortFilterProxyModel::data(index, m_nameRole);
    case BadgeRole: {
        if (QSortFilterProxyModel::data(index, m_dirRole).toBool())
            return QStringLiteral("文件夹");
        if (QSortFilterProxyModel::data(index, m_videoRole).toBool()) {
            const WatchProgress p = progressAt(index);
            return p.duration > 0 ? clock(p.duration) : QStringLiteral("视频");
        }
        const QString path = QSortFilterProxyModel::data(index, m_pathRole).toString();
        return sharedPipeline()->isAnimated(path) ? QFileInfo(path).suffix().toUpper() : QString();
    }
    case SubtitleRole: {
        const WatchProgress p = progressAt(index);
        return p.finished ? QStringLiteral("已看完") : p.position > 5 ? QStringLiteral("看到 ") + clock(p.position) : QString();
    }
    default: return QSortFilterProxyModel::data(index, role);
    }
}

QHash<int, QByteArray> MediaListModel::roleNames() const
{
    QHash<int, QByteArray> roles = sourceModel() ? sourceModel()->roleNames() : QHash<int, QByteArray>();
    roles.insert(SourceRole, "source");
    roles.insert(TitleRole, "title");
    roles.insert(BadgeRole, "badge");
    roles.insert(SubtitleRole, "subtitle");
    return roles;
}

QString MediaListModel::pathAt(int row) const
{
    return row >= 0 && row < rowCount() ? data(index(row, 0), m_pathRole).toString() : QString();
}

int MediaListModel::rowOfPath(const QString &path) const
{
    if (path.isEmpty())
        return -1;
    for (int r = 0; r < rowCount(); ++r)
        if (data(index(r, 0), m_pathRole).toString() == path)
            return r;
    return -1;
}

} // namespace mitemite
