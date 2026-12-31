// freedesktop thumbnail spec names, shared with Dolphin: ~/.cache/thumbnails/<flavor>/md5(uri).png
#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QString>

namespace mitemite::thumbs {

enum class Flavor { Normal = 128, Large = 256, XLarge = 512, XXLarge = 1024 };

// $XDG_CACHE_HOME/thumbnails, else ~/.cache/thumbnails
QString rootDir();
QString flavorDir(Flavor flavor);
// Smallest flavor whose edge is at least px
Flavor flavorFor(int px);
// file:// URI, fully percent-encoded as KIO and GLib hash it
QByteArray uriFor(const QString &path);
// Lowercase hex md5 of the URI
QString hashFor(const QString &path);
QString thumbnailPath(const QString &path, Flavor flavor);
QString failPath(const QString &path);

// tEXt key/value pairs of a PNG, without decoding it
QHash<QString, QString> readPngText(const QString &pngPath);

// True when the thumbnail's Thumb::MTime (and Thumb::Size, when written) match the file
bool isFresh(const QString &thumbPath, const QString &sourcePath);

// Writes a PNG with the spec's text keys, atomically, mode 0600
bool save(const QImage &thumb, const QString &sourcePath, Flavor flavor, const QString &mime = {});
// Marks a file that could not be thumbnailed, so it is not retried until it changes
void saveFailure(const QString &sourcePath);

} // namespace mitemite::thumbs
