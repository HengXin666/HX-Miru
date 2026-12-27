#include "MediaListModel.h"

#include "ImagePipeline.h"
#include "MiruTypes.h"

#include <QFileInfo>

namespace miru {

MediaListModel::MediaListModel(QObject *parent) : QIdentityProxyModel(parent)
{
}

void MediaListModel::setDirModel(QAbstractItemModel *model)
{
    if (model == sourceModel())
        return;
    setSourceModel(model);
    m_pathRole = m_nameRole = m_videoRole = -1;
    if (model) {
        const auto roles = model->roleNames();
        m_pathRole = roles.key("path", -1);
        m_nameRole = roles.key("name", -1);
        m_videoRole = roles.key("isVideo", -1);
    }
    emit dirModelChanged();
}

QVariant MediaListModel::data(const QModelIndex &index, int role) const
{
    switch (role) {
    case SourceRole: return sharedPipeline()->thumbUrl(QIdentityProxyModel::data(index, m_pathRole).toString());
    case TitleRole: return QIdentityProxyModel::data(index, m_nameRole);
    case BadgeRole: {
        if (QIdentityProxyModel::data(index, m_videoRole).toBool())
            return QStringLiteral("视频");
        const QString path = QIdentityProxyModel::data(index, m_pathRole).toString();
        return sharedPipeline()->isAnimated(path) ? QFileInfo(path).suffix().toUpper() : QString();
    }
    default: return QIdentityProxyModel::data(index, role);
    }
}

QHash<int, QByteArray> MediaListModel::roleNames() const
{
    QHash<int, QByteArray> roles = QIdentityProxyModel::roleNames();
    roles.insert(SourceRole, "source");
    roles.insert(TitleRole, "title");
    roles.insert(BadgeRole, "badge");
    return roles;
}

} // namespace miru
