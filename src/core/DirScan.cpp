#include "DirScan.h"

#include "NaturalSort.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace mitemite {

bool entryLess(const DirEntry &a, const DirEntry &b)
{
    if (a.isDir != b.isDir)
        return a.isDir;
    // QCollator caches lazily, so each thread keeps its own
    thread_local const NaturalSort sort;
    const int res = sort.compare(a.name, b.name);
    return res != 0 ? res < 0 : a.path < b.path;
}

QList<DirEntry> scanDirectory(const QString &dir, const ScanOptions &options)
{
    QDir::Filters filters = QDir::Files | QDir::NoDotAndDotDot;
    if (options.includeDirs)
        filters |= QDir::Dirs;
    if (options.includeHidden)
        filters |= QDir::Hidden;
    const QFileInfoList infos = QDir(dir).entryInfoList(filters, QDir::NoSort);

    QList<DirEntry> out;
    out.reserve(infos.size());
    for (const QFileInfo &info : infos) {
        DirEntry e;
        e.path = info.absoluteFilePath();
        e.name = info.fileName();
        e.isDir = info.isDir();
        if (!e.isDir) {
            e.kind = options.sniffContent ? kindOf(e.path) : kindBySuffix(e.name);
            if (e.kind == MediaKind::Other)
                continue;
            e.size = info.size();
        }
        e.mtime = info.lastModified();
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), entryLess);
    return out;
}

} // namespace mitemite
