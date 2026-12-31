#include "MediaTypes.h"

#include <QFileInfo>
#include <QMimeDatabase>
#include <QSet>

using namespace Qt::StringLiterals;

namespace mitemite {
namespace {

const QSet<QString> &imageSuffixes()
{
    static const QSet<QString> s{u"jpg"_s,  u"jpeg"_s, u"jpe"_s,  u"jfif"_s, u"png"_s,  u"apng"_s, u"gif"_s, u"webp"_s,
                                 u"bmp"_s,  u"tif"_s,  u"tiff"_s, u"avif"_s, u"heic"_s, u"heif"_s, u"jxl"_s, u"svg"_s,
                                 u"svgz"_s, u"ico"_s,  u"tga"_s,  u"psd"_s,  u"exr"_s,  u"hdr"_s,  u"pnm"_s, u"ppm"_s,
                                 u"pgm"_s,  u"pbm"_s,  u"qoi"_s,  u"jp2"_s,  u"j2k"_s,  u"dng"_s,  u"cr2"_s, u"nef"_s,
                                 u"arw"_s,  u"kra"_s,  u"ora"_s,  u"xcf"_s};
    return s;
}

const QSet<QString> &videoSuffixes()
{
    static const QSet<QString> s{u"mkv"_s, u"mp4"_s,  u"m4v"_s, u"webm"_s, u"avi"_s,  u"mov"_s, u"wmv"_s, u"flv"_s,
                                 u"ts"_s,  u"m2ts"_s, u"mts"_s, u"mpg"_s,  u"mpeg"_s, u"ogv"_s, u"3gp"_s, u"rmvb"_s,
                                 u"rm"_s,  u"vob"_s,  u"asf"_s, u"f4v"_s,  u"divx"_s, u"y4m"_s};
    return s;
}

// Suffixes that are known not to be media, so no content sniff is spent on them
const QSet<QString> &otherSuffixes()
{
    static const QSet<QString> s{u"ass"_s,     u"ssa"_s,  u"srt"_s, u"vtt"_s,  u"sub"_s, u"idx"_s, u"sup"_s, u"txt"_s,
                                 u"json"_s,    u"nfo"_s,  u"md"_s,  u"zip"_s,  u"rar"_s, u"7z"_s,  u"pdf"_s, u"mka"_s,
                                 u"flac"_s,    u"mp3"_s,  u"aac"_s, u"opus"_s, u"ogg"_s, u"wav"_s, u"ttf"_s, u"otf"_s,
                                 u"torrent"_s, u"part"_s, u"tmp"_s, u"xmp"_s,  u"lrc"_s};
    return s;
}

QString suffixOf(const QString &fileName)
{
    const qsizetype dot = fileName.lastIndexOf(u'.');
    if (dot <= 0 || dot == fileName.size() - 1)
        return {};
    return fileName.sliced(dot + 1).toLower();
}

} // namespace

MediaKind kindBySuffix(const QString &fileName)
{
    const QString suffix = suffixOf(fileName);
    if (imageSuffixes().contains(suffix))
        return MediaKind::Image;
    if (videoSuffixes().contains(suffix))
        return MediaKind::Video;
    return MediaKind::Other;
}

MediaKind kindOf(const QString &path)
{
    const MediaKind bySuffix = kindBySuffix(path);
    if (bySuffix != MediaKind::Other || otherSuffixes().contains(suffixOf(path)))
        return bySuffix;
    static const QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(path, QMimeDatabase::MatchContent).name();
    if (mime.startsWith(u"image/"))
        return MediaKind::Image;
    if (mime.startsWith(u"video/"))
        return MediaKind::Video;
    return MediaKind::Other;
}

bool mayBeAnimated(const QString &fileName)
{
    const QString suffix = suffixOf(fileName);
    return suffix == u"gif" || suffix == u"webp" || suffix == u"apng" || suffix == u"png" || suffix == u"avif" ||
           suffix == u"jxl";
}

bool isSubtitleFile(const QString &fileName)
{
    static const QSet<QString> s{u"ass"_s, u"ssa"_s, u"srt"_s, u"vtt"_s, u"sub"_s, u"sup"_s, u"idx"_s};
    return s.contains(suffixOf(fileName));
}

} // namespace mitemite
