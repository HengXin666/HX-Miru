#include "DirModel.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace mitemite {

DirModel::DirModel(QObject *parent) : QAbstractListModel(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] { startScan(false); });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
}

int DirModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant DirModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const DirEntry &e = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return e.name;
    case PathRole: return e.path;
    case SizeRole: return e.size;
    case MtimeRole: return e.mtime;
    case IsVideoRole: return e.kind == MediaKind::Video;
    case IsImageRole: return e.kind == MediaKind::Image;
    case IsDirRole: return e.isDir;
    default: return {};
    }
}

QHash<int, QByteArray> DirModel::roleNames() const
{
    return {{PathRole, "path"},       {NameRole, "name"},       {SizeRole, "size"},  {MtimeRole, "mtime"},
            {IsVideoRole, "isVideo"}, {IsImageRole, "isImage"}, {IsDirRole, "isDir"}};
}

void DirModel::setFolder(const QString &folder)
{
    const QString clean = folder.isEmpty() ? QString() : QDir(folder).absolutePath();
    if (clean == m_folder)
        return;
    m_folder = clean;
    rewatch();
    emit folderChanged();
    startScan(true);
}

void DirModel::setFilter(Filter filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    emit filterChanged();
    applyReset(m_all);
}

void DirModel::setShowDirs(bool on)
{
    if (on == m_options.includeDirs)
        return;
    m_options.includeDirs = on;
    emit showDirsChanged();
    startScan(true);
}

void DirModel::openFile(const QString &path)
{
    setFolder(QFileInfo(path).absolutePath());
}

int DirModel::indexOfPath(const QString &path) const
{
    if (m_indexDirty) {
        m_index.clear();
        m_index.reserve(m_rows.size());
        for (int i = 0; i < m_rows.size(); ++i)
            m_index.insert(m_rows.at(i).path, i);
        m_indexDirty = false;
    }
    return m_index.value(QFileInfo(path).absoluteFilePath(), -1);
}

QString DirModel::pathAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row).path : QString();
}

bool DirModel::isVideoAt(int row) const
{
    return row >= 0 && row < m_rows.size() && m_rows.at(row).kind == MediaKind::Video;
}

int DirModel::stepFrom(int row, int step, bool imagesOnly) const
{
    if (step == 0)
        return row;
    const int dir = step > 0 ? 1 : -1;
    int left = std::abs(step);
    for (int i = row + dir; i >= 0 && i < m_rows.size(); i += dir) {
        const DirEntry &e = m_rows.at(i);
        if (e.isDir || (imagesOnly && e.kind != MediaKind::Image))
            continue;
        if (--left == 0)
            return i;
    }
    return -1;
}

QVariantMap DirModel::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_rows.size())
        return m;
    const QHash<int, QByteArray> names = roleNames();
    for (auto it = names.begin(); it != names.end(); ++it)
        m.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    return m;
}

void DirModel::refresh()
{
    startScan(false);
}

bool DirModel::accepts(const DirEntry &e) const
{
    if (e.isDir)
        return true;
    switch (m_filter) {
    case Images: return e.kind == MediaKind::Image;
    case Videos: return e.kind == MediaKind::Video;
    default: return true;
    }
}

void DirModel::setLoading(bool on)
{
    if (on != m_loading) {
        m_loading = on;
        emit loadingChanged();
    }
}

void DirModel::rewatch()
{
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (!m_folder.isEmpty() && QFileInfo(m_folder).isDir())
        m_watcher.addPath(m_folder);
}

void DirModel::startScan(bool reset)
{
    const quint64 gen = ++m_generation;
    if (reset)
        applyReset({});
    if (m_folder.isEmpty())
        return;
    setLoading(true);
    QPointer<DirModel> self(this);
    const QString folder = m_folder;
    const ScanOptions options = m_options;
    // Result lands on the GUI thread; stale generations are dropped there
    (void)QtConcurrent::run([self, gen, reset, folder, options] {
        QList<DirEntry> all = scanDirectory(folder, options);
        if (!self)
            return;
        QMetaObject::invokeMethod(
            self,
            [self, gen, reset, all = std::move(all)]() mutable {
                if (self)
                    self->onScanned(gen, reset, std::move(all));
            },
            Qt::QueuedConnection);
    });
}

void DirModel::onScanned(quint64 generation, bool reset, QList<DirEntry> all)
{
    if (generation != m_generation)
        return;
    setLoading(false);
    if (reset)
        applyReset(std::move(all));
    else
        applyDiff(std::move(all));
    // A watched directory that was recreated drops out of the watcher
    if (m_watcher.directories().isEmpty())
        rewatch();
    if (reset)
        emit loaded();
}

void DirModel::applyReset(QList<DirEntry> all)
{
    const int before = int(m_rows.size());
    beginResetModel();
    m_all = std::move(all);
    m_rows.clear();
    for (const DirEntry &e : std::as_const(m_all))
        if (accepts(e))
            m_rows.push_back(e);
    m_indexDirty = true;
    endResetModel();
    if (before != m_rows.size())
        emit countChanged();
}

void DirModel::applyDiff(QList<DirEntry> all)
{
    QHash<QString, const DirEntry *> fresh;
    fresh.reserve(all.size());
    for (const DirEntry &e : all)
        if (accepts(e))
            fresh.insert(e.path, &e);
    const int before = int(m_rows.size());

    // Removals from the back so earlier rows keep their numbers; changed entries are updated in place
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
        const DirEntry *now = fresh.value(m_rows.at(i).path);
        if (!now) {
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        } else if (!now->sameContent(m_rows.at(i)) || now->kind != m_rows.at(i).kind) {
            m_rows[i] = *now;
            emit dataChanged(index(i), index(i));
        }
    }
    QSet<QString> present;
    present.reserve(m_rows.size());
    for (const DirEntry &e : std::as_const(m_rows))
        present.insert(e.path);
    // New files go where the sort puts them; existing rows never move
    for (const DirEntry &e : std::as_const(all)) {
        if (!accepts(e) || present.contains(e.path))
            continue;
        const int at = int(std::lower_bound(m_rows.begin(), m_rows.end(), e, entryLess) - m_rows.begin());
        beginInsertRows({}, at, at);
        m_rows.insert(at, e);
        endInsertRows();
    }
    m_all = std::move(all);
    m_indexDirty = true;
    if (before != m_rows.size())
        emit countChanged();
}

} // namespace mitemite
