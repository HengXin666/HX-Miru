#include "WatchHistory.h"

#include "MpvConfig.h"
#include "ThumbnailPaths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>

namespace mitemite {

namespace {

// Removes path only when it is a plain file (not a link, not a directory) directly inside dir
bool removeInside(const QString &dir, const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || QDir::cleanPath(info.absolutePath()) != QDir::cleanPath(dir))
        return false;
    return QFile::remove(info.absoluteFilePath());
}

} // namespace

QString watchLaterName(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Md5).toHex().toUpper());
}

ClearResult clearWatchData(const ClearOptions &options, const QString &stateDir)
{
    const QString state = stateDir.isEmpty() ? mitemiteStateDir() : stateDir;
    ProgressStore store(state);
    ClearResult r;
    QStringList paths;
    for (const ProgressStore::Entry &e : store.recent(-1))
        paths.append(e.path);
    r.history = store.clearHistory();

    if (options.thumbnails) {
        using thumbs::Flavor;
        for (const QString &p : std::as_const(paths)) {
            for (Flavor f : {Flavor::Normal, Flavor::Large, Flavor::XLarge, Flavor::XXLarge})
                r.thumbnails += removeInside(thumbs::flavorDir(f), thumbs::thumbnailPath(p, f));
            r.thumbnails += removeInside(QFileInfo(thumbs::failPath(p)).absolutePath(), thumbs::failPath(p));
        }
    }
    if (options.resume) {
        r.resume = store.forgetAll();
        const QString dir = state + QStringLiteral("/watch_later");
        const QFileInfoList files = QDir(dir).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoSymLinks);
        for (const QFileInfo &f : files)
            r.watchLater += removeInside(dir, f.absoluteFilePath());
    }
    return r;
}

} // namespace mitemite
