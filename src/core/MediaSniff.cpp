#include "MediaSniff.h"

#include <QFile>
#include <QFileInfo>

namespace mitemite {

bool containerMatches(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(12);
    if (head.isEmpty())
        return false;
    const QString ext = QFileInfo(path).suffix().toLower();
    const auto at = [&head](int offset, QByteArrayView sig) { return head.mid(offset, sig.size()) == sig; };
    if (ext == u"mkv" || ext == u"webm" || ext == u"mka" || ext == u"mk3d")
        return at(0, "\x1a\x45\xdf\xa3");
    if (ext == u"mp4" || ext == u"m4v" || ext == u"mov" || ext == u"3gp" || ext == u"3g2") {
        for (QByteArrayView box : {"ftyp", "moov", "mdat", "free", "wide", "skip", "pnot"})
            if (at(4, box))
                return true;
        return false;
    }
    if (ext == u"avi")
        return at(0, "RIFF") && at(8, "AVI ");
    if (ext == u"flv")
        return at(0, "FLV");
    if (ext == u"wmv" || ext == u"asf")
        return at(0, "\x30\x26\xb2\x75");
    if (ext == u"ts" || ext == u"m2ts" || ext == u"mts")
        return at(0, "\x47") || at(4, "\x47"); // m2ts packets carry a 4-byte time code first
    return true;
}

} // namespace mitemite
