#include "LegacyDirs.h"

#include "MpvConfig.h"

#include <QDir>
#include <QFileInfo>

namespace mitemite {
namespace {

QString xdgBase(const char *var, const QString &fallback)
{
    const QString base = qEnvironmentVariable(var);
    return base.isEmpty() || !QDir::isAbsolutePath(base) ? QDir::homePath() + fallback : base;
}

// path.old, else path.old.1, path.old.2, ... whichever is free
QString freePath(const QString &path)
{
    QString candidate = path + QStringLiteral(".old");
    for (int n = 1; QFileInfo::exists(candidate) || QFileInfo(candidate).isSymLink(); ++n)
        candidate = path + QStringLiteral(".old.") + QString::number(n);
    return candidate;
}

bool taken(const QString &path)
{
    return QFileInfo::exists(path) || QFileInfo(path).isSymLink();
}

} // namespace

int mergeDirInto(const QString &from, const QString &to)
{
    const QFileInfo src(from);
    if (!src.isDir() || src.isSymLink())
        return 0;
    if (!taken(to)) {
        QDir().mkpath(QFileInfo(to).absolutePath());
        return QDir().rename(from, to) ? 1 : 0;
    }
    int moved = 0;
    const QDir in(from);
    const auto filters = QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot;
    for (const QString &name : in.entryList(filters)) {
        QString target = QDir(to).filePath(name);
        if (taken(target))
            target = freePath(target);
        if (QDir().rename(in.filePath(name), target))
            ++moved;
    }
    QDir().rmdir(from);
    return moved;
}

void migrateLegacyDirs()
{
    const QString legacy = QStringLiteral("/hx-miru");
    mergeDirInto(xdgBase("XDG_CONFIG_HOME", QStringLiteral("/.config")) + legacy, mitemiteConfigDir());
    mergeDirInto(xdgBase("XDG_STATE_HOME", QStringLiteral("/.local/state")) + legacy, mitemiteStateDir());

    const QDir config(mitemiteConfigDir());
    const QString oldIni = config.filePath(QStringLiteral("hx-miru.ini"));
    const QString newIni = config.filePath(QStringLiteral("hx-mitemite.ini"));
    if (QFileInfo::exists(oldIni))
        QDir().rename(oldIni, taken(newIni) ? freePath(newIni) : newIni);

    // mpv's watch_later of earlier builds: positions there resumed watched files at their end; only its own files
    // and links go (a link's target stays), anything else keeps the directory
    const QDir watchLater(mitemiteStateDir() + QStringLiteral("/watch_later"));
    for (const QFileInfo &f : watchLater.entryInfoList(QDir::Files | QDir::System | QDir::Hidden | QDir::NoDotAndDotDot))
        QFile::remove(f.absoluteFilePath());
    QDir().rmdir(watchLater.path());
}

} // namespace mitemite
