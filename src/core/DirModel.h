// Media files of one directory in Dolphin's order, kept up to date by a file system watcher
#pragma once

#include "DirScan.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QHash>
#include <QTimer>

namespace mitemite {

class DirModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(Filter filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool showDirs READ showDirs WRITE setShowDirs NOTIFY showDirsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Filter { All, Images, Videos };
    Q_ENUM(Filter)
    enum Role { PathRole = Qt::UserRole + 1, NameRole, SizeRole, MtimeRole, IsVideoRole, IsImageRole, IsDirRole };
    Q_ENUM(Role)

    explicit DirModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    Filter filter() const { return m_filter; }
    void setFilter(Filter filter);
    bool showDirs() const { return m_options.includeDirs; }
    void setShowDirs(bool on);
    bool loading() const { return m_loading; }

    // Sets folder to the file's directory; loaded() follows, then indexOfPath(path) finds it
    Q_INVOKABLE void openFile(const QString &path);
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE bool isVideoAt(int row) const;
    // Row with step images (or videos) away from row, skipping the other kind; -1 at the ends
    Q_INVOKABLE int stepFrom(int row, int step, bool imagesOnly) const;
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE void refresh();

    const QList<DirEntry> &entries() const { return m_rows; }

signals:
    void folderChanged();
    void filterChanged();
    void showDirsChanged();
    void loadingChanged();
    void countChanged();
    // First listing of a folder is in
    void loaded();

private:
    void startScan(bool reset);
    void onScanned(quint64 generation, bool reset, QList<DirEntry> all);
    void applyReset(QList<DirEntry> all);
    void applyDiff(QList<DirEntry> all);
    bool accepts(const DirEntry &e) const;
    void setLoading(bool on);
    void rewatch();

    QString m_folder;
    Filter m_filter = All;
    ScanOptions m_options;
    QList<DirEntry> m_all;  // unfiltered, sorted
    QList<DirEntry> m_rows; // filtered, what the view shows
    mutable QHash<QString, int> m_index;
    mutable bool m_indexDirty = true;
    quint64 m_generation = 0;
    bool m_loading = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

} // namespace mitemite
