// 最近播放: videos from progress.json, newest first, for the 最近播放 home page; entries can be taken out (only the
// record: the video file and its resume position stay) and put back
#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>

namespace mitemite {

class RecentShelf : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { PathRole = Qt::UserRole + 1, TitleRole, SourceRole, BadgeRole, SubtitleRole, FolderRole };

    // Empty stateDir: mitemiteStateDir(), as the player saves there
    explicit RecentShelf(QObject *parent = nullptr, const QString &stateDir = {});

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Re-reads progress.json; files that no longer exist are left out
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(int row) const;
    // Takes these rows out of the history; returns [{path, watched}] for restore (撤销)
    Q_INVOKABLE QVariantList remove(const QVariantList &rows);
    // Every history entry, the ones not shown (past the limit, missing files) included
    Q_INVOKABLE QVariantList clear();
    Q_INVOKABLE void restore(const QVariantList &marks);

signals:
    void countChanged();

private:
    struct Item
    {
        QString path;
        QString title;
        QString folder;
        QString cover;
        QString badge;    // 已看完 | NN%
        QString subtitle; // folder name
    };

    static constexpr int kLimit = 48;
    QString m_stateDir;
    QList<Item> m_items;
};

} // namespace mitemite
