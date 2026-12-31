#include "AnimeShelf.h"

#include "AnimeLibrary.h"
#include "ImagePipeline.h"
#include "MiteMiteTypes.h"
#include "NaturalSort.h"

#include <QDir>

#include <algorithm>

namespace mitemite {
namespace {

QString episodeLabel(const QVariantMap &ep)
{
    const int n = ep.value(QStringLiteral("episode")).toInt();
    if (ep.value(QStringLiteral("special")).toBool())
        return QStringLiteral("特别篇");
    return n > 0 ? QStringLiteral("第 %1 集").arg(n) : ep.value(QStringLiteral("name")).toString();
}

} // namespace

AnimeShelf::AnimeShelf(QObject *parent) : QAbstractListModel(parent)
{
}

void AnimeShelf::setRoot(const QString &root)
{
    if (root == m_root)
        return;
    m_root = root;
    emit rootChanged();
    refresh();
}

void AnimeShelf::refresh()
{
    beginResetModel();
    m_shows.clear();
    QDir dir(m_root);
    QStringList names = m_root.isEmpty() ? QStringList()
                                         : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    std::sort(names.begin(), names.end(), NaturalSort());
    for (const QString &name : std::as_const(names)) {
        AnimeLibrary lib;
        lib.setFolder(dir.filePath(name));
        const QVariantList eps = lib.episodes();
        if (eps.isEmpty())
            continue;
        Show s;
        s.path = lib.folder();
        s.title = name;
        s.episodes = int(eps.size());
        s.cover = sharedPipeline()->thumbUrl(eps.first().toMap().value(QStringLiteral("path")).toString());
        s.continuePath = lib.continuePath();
        int watched = 0;
        for (const QVariant &v : eps) {
            const QVariantMap ep = v.toMap();
            if (ep.value(QStringLiteral("finished")).toBool())
                ++watched;
            if (ep.value(QStringLiteral("path")).toString() == s.continuePath) {
                const bool started = ep.value(QStringLiteral("position")).toDouble() > 0 || watched > 0;
                s.continueLabel = (started ? QStringLiteral("继续看 ") : QStringLiteral("从 ")) + episodeLabel(ep) +
                                  (started ? QString() : QStringLiteral(" 开始"));
            }
        }
        if (watched == s.episodes)
            s.continueLabel = QStringLiteral("已看完");
        m_shows.append(s);
    }
    endResetModel();
    emit countChanged();
}

int AnimeShelf::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shows.size());
}

QVariant AnimeShelf::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_shows.size())
        return {};
    const Show &s = m_shows.at(index.row());
    switch (role) {
    case PathRole: return s.path;
    case TitleRole: return s.title;
    case SourceRole: return s.cover;
    case BadgeRole: return QStringLiteral("%1 集").arg(s.episodes);
    case EpisodesRole: return s.episodes;
    case ContinuePathRole: return s.continuePath;
    case ContinueLabelRole:
    case SubtitleRole: return s.continueLabel;
    default: return {};
    }
}

QHash<int, QByteArray> AnimeShelf::roleNames() const
{
    return {{PathRole, "path"},         {TitleRole, "title"},           {SourceRole, "source"},
            {BadgeRole, "badge"},       {EpisodesRole, "episodes"},     {ContinuePathRole, "continuePath"},
            {ContinueLabelRole, "continueLabel"}, {SubtitleRole, "subtitle"}};
}

QVariantMap AnimeShelf::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_shows.size())
        return m;
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        m.insert(QString::fromUtf8(it.value()), data(index(row), it.key()));
    return m;
}

} // namespace mitemite
