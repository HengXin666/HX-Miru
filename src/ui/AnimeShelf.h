// The anime root's subfolders as shows: cover, episode count and where to continue
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>

namespace mitemite {

class AnimeShelf : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString root READ root WRITE setRoot NOTIFY rootChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { PathRole = Qt::UserRole + 1, TitleRole, SourceRole, BadgeRole, EpisodesRole, ContinuePathRole,
                ContinueLabelRole, SubtitleRole };

    explicit AnimeShelf(QObject *parent = nullptr);

    QString root() const { return m_root; }
    void setRoot(const QString &root);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void rootChanged();
    void countChanged();

private:
    struct Show
    {
        QString path;
        QString title;
        QString cover; // thumbnail URL of the first episode
        int episodes = 0;
        QString continuePath;
        QString continueLabel; // 继续看 第 N 集 | 从 第 1 集 开始 | 已看完
    };

    QString m_root;
    QList<Show> m_shows;
};

} // namespace mitemite
