// A DirModel seen through ThumbnailGrid's role names: source (thumbnail URL), title and badge. filesOnly hides
// the folders (the viewer's filmstrip); rows then differ from the DirModel's, so callers go by path. While not
// active (its view is hidden) source is empty, so a hidden grid asks for no thumbnails and drops what it asked
#pragma once

#include <QQmlEngine>
#include <QSortFilterProxyModel>

namespace mitemite {

class MediaListModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel *dirModel READ sourceModel WRITE setDirModel NOTIFY dirModelChanged)
    Q_PROPERTY(bool filesOnly READ filesOnly WRITE setFilesOnly NOTIFY filesOnlyChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    enum Role { SourceRole = Qt::UserRole + 100, TitleRole, BadgeRole };

    explicit MediaListModel(QObject *parent = nullptr);

    void setDirModel(QAbstractItemModel *model);
    bool filesOnly() const { return m_filesOnly; }
    void setFilesOnly(bool on);
    bool active() const { return m_active; }
    void setActive(bool on);
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE int rowOfPath(const QString &path) const;

signals:
    void dirModelChanged();
    void filesOnlyChanged();
    void activeChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    int m_pathRole = -1;
    int m_nameRole = -1;
    int m_videoRole = -1;
    int m_dirRole = -1;
    bool m_filesOnly = false;
    bool m_active = true;
};

} // namespace mitemite
