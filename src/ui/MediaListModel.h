// A DirModel seen through ThumbnailGrid's role names: source (thumbnail URL), title and badge
#pragma once

#include <QIdentityProxyModel>
#include <QQmlEngine>

namespace miru {

class MediaListModel : public QIdentityProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel *dirModel READ sourceModel WRITE setDirModel NOTIFY dirModelChanged)

public:
    enum Role { SourceRole = Qt::UserRole + 100, TitleRole, BadgeRole };

    explicit MediaListModel(QObject *parent = nullptr);

    void setDirModel(QAbstractItemModel *model);
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void dirModelChanged();

private:
    int m_pathRole = -1;
    int m_nameRole = -1;
    int m_videoRole = -1;
};

} // namespace miru
