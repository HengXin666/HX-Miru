// One directory listing pass: media entries, classified and sorted; runs off the GUI thread
#pragma once

#include "MediaTypes.h"

#include <QDateTime>
#include <QList>
#include <QString>

namespace mitemite {

struct DirEntry
{
    QString path;
    QString name;
    qint64 size = 0;
    QDateTime mtime;
    MediaKind kind = MediaKind::Other;
    bool isDir = false;

    bool sameContent(const DirEntry &o) const { return size == o.size && mtime == o.mtime; }
};

struct ScanOptions
{
    bool includeDirs = false;
    bool includeHidden = false;
    bool sniffContent = true; // QMimeDatabase for unknown suffixes
};

// Directories first, then names by NaturalSort
bool entryLess(const DirEntry &a, const DirEntry &b);

// Lists media files (and subdirectories when asked) of dir, sorted by entryLess
QList<DirEntry> scanDirectory(const QString &dir, const ScanOptions &options);

} // namespace mitemite
