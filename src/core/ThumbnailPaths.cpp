#include "ThumbnailPaths.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

namespace mitemite::thumbs {
namespace {

QString flavorName(Flavor f)
{
    switch (f) {
    case Flavor::Normal: return QStringLiteral("normal");
    case Flavor::Large: return QStringLiteral("large");
    case Flavor::XLarge: return QStringLiteral("x-large");
    case Flavor::XXLarge: return QStringLiteral("xx-large");
    }
    return QStringLiteral("normal");
}

bool ensureDir(const QString &dir)
{
    // The spec wants the cache private: 0700
    if (!QDir().mkpath(dir))
        return false;
    return QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

bool writePng(const QImage &img, const QString &target)
{
    if (!ensureDir(QFileInfo(target).absolutePath()))
        return false;
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!img.save(&file, "PNG"))
        return false;
    return file.commit();
}

void setSourceKeys(QImage &img, const QString &sourcePath)
{
    const QFileInfo info(sourcePath);
    img.setText(QStringLiteral("Thumb::URI"), QString::fromLatin1(uriFor(sourcePath)));
    img.setText(QStringLiteral("Thumb::MTime"), QString::number(info.lastModified().toSecsSinceEpoch()));
    img.setText(QStringLiteral("Thumb::Size"), QString::number(info.size()));
    img.setText(QStringLiteral("Software"), QStringLiteral("hx-mitemite"));
}

quint32 be32(const char *p)
{
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[0]) << 24 | quint32(u[1]) << 16 | quint32(u[2]) << 8 | u[3];
}

QByteArray inflate(const QByteArray &zlib)
{
    // qUncompress wants the expected size up front; it grows the buffer when the guess is short
    QByteArray framed(4, '\0');
    const quint32 guess = quint32(std::max<qsizetype>(zlib.size() * 4, 256));
    for (int b = 0; b < 4; ++b)
        framed[b] = char(guess >> (24 - 8 * b));
    return qUncompress(framed + zlib);
}

// Qt writes long values as zTXt and non-Latin-1 ones as iTXt, so all three kinds are read
std::pair<QString, QString> textChunk(const QByteArray &type, const QByteArray &body)
{
    const qsizetype nul = body.indexOf('\0');
    if (nul <= 0)
        return {};
    const QString key = QString::fromLatin1(body.left(nul));
    if (type == "tEXt")
        return {key, QString::fromLatin1(body.mid(nul + 1))};
    if (type == "zTXt")
        return {key, QString::fromLatin1(inflate(body.mid(nul + 2)))};
    // iTXt: flag, method, language\0, translated key\0, text
    const bool compressed = nul + 1 < body.size() && body.at(nul + 1) != 0;
    const qsizetype lang = body.indexOf('\0', nul + 3);
    const qsizetype trans = lang < 0 ? -1 : body.indexOf('\0', lang + 1);
    if (trans < 0)
        return {};
    const QByteArray text = body.mid(trans + 1);
    return {key, QString::fromUtf8(compressed ? inflate(text) : text)};
}

} // namespace

QHash<QString, QString> readPngText(const QString &pngPath)
{
    // QImageReader::text() splits keys at ':', which breaks "Thumb::URI", so the tEXt chunks are read directly
    QHash<QString, QString> out;
    QFile file(pngPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024)
        return out;
    const QByteArray d = file.readAll();
    if (!d.startsWith("\x89PNG\r\n\x1a\n"))
        return out;
    for (qsizetype i = 8; i + 12 <= d.size();) {
        const qsizetype len = be32(d.constData() + i);
        const QByteArray type = d.mid(i + 4, 4);
        if (len < 0 || i + 12 + len > d.size() || type == "IEND")
            break;
        if (type == "tEXt" || type == "zTXt" || type == "iTXt") {
            const auto [key, value] = textChunk(type, d.mid(i + 8, len));
            if (!key.isEmpty())
                out.insert(key, value);
        }
        i += 12 + len;
    }
    return out;
}

QString rootDir()
{
    QString cache = qEnvironmentVariable("XDG_CACHE_HOME");
    if (cache.isEmpty() || !QDir::isAbsolutePath(cache))
        cache = QDir::homePath() + QStringLiteral("/.cache");
    return cache + QStringLiteral("/thumbnails");
}

QString flavorDir(Flavor flavor)
{
    return rootDir() + u'/' + flavorName(flavor);
}

Flavor flavorFor(int px)
{
    for (Flavor f : {Flavor::Normal, Flavor::Large, Flavor::XLarge})
        if (px <= int(f))
            return f;
    return Flavor::XXLarge;
}

QByteArray uriFor(const QString &path)
{
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toEncoded(QUrl::FullyEncoded);
}

QString hashFor(const QString &path)
{
    return QString::fromLatin1(QCryptographicHash::hash(uriFor(path), QCryptographicHash::Md5).toHex());
}

QString thumbnailPath(const QString &path, Flavor flavor)
{
    return flavorDir(flavor) + u'/' + hashFor(path) + QStringLiteral(".png");
}

QString failPath(const QString &path)
{
    return rootDir() + QStringLiteral("/fail/hx-mitemite/") + hashFor(path) + QStringLiteral(".png");
}

bool isFresh(const QString &thumbPath, const QString &sourcePath)
{
    const QHash<QString, QString> keys = readPngText(thumbPath);
    const QFileInfo info(sourcePath);
    const QString mtime = keys.value(QStringLiteral("Thumb::MTime"));
    if (mtime.isEmpty() || mtime.toLongLong() != info.lastModified().toSecsSinceEpoch())
        return false;
    const QString size = keys.value(QStringLiteral("Thumb::Size"));
    return size.isEmpty() || size.toLongLong() == info.size();
}

bool save(const QImage &thumb, const QString &sourcePath, Flavor flavor, const QString &mime)
{
    QImage img = thumb.hasAlphaChannel() ? thumb.convertToFormat(QImage::Format_ARGB32)
                                         : thumb.convertToFormat(QImage::Format_RGB32);
    setSourceKeys(img, sourcePath);
    if (!mime.isEmpty())
        img.setText(QStringLiteral("Thumb::Mimetype"), mime);
    return writePng(img, thumbnailPath(sourcePath, flavor));
}

void saveFailure(const QString &sourcePath)
{
    QImage img(1, 1, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    setSourceKeys(img, sourcePath);
    writePng(img, failPath(sourcePath));
}

} // namespace mitemite::thumbs
