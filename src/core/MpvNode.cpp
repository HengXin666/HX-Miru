#include "MpvNode.h"

#include <QImage>
#include <QVariantList>
#include <QVariantMap>

namespace mitemite {

QVariant nodeToVariant(const mpv_node *node)
{
    if (!node)
        return {};
    switch (node->format) {
    case MPV_FORMAT_STRING:
    case MPV_FORMAT_OSD_STRING: return QString::fromUtf8(node->u.string);
    case MPV_FORMAT_FLAG: return bool(node->u.flag);
    case MPV_FORMAT_INT64: return qint64(node->u.int64);
    case MPV_FORMAT_DOUBLE: return node->u.double_;
    case MPV_FORMAT_NODE_ARRAY: {
        QVariantList list;
        list.reserve(node->u.list->num);
        for (int i = 0; i < node->u.list->num; ++i)
            list.append(nodeToVariant(&node->u.list->values[i]));
        return list;
    }
    case MPV_FORMAT_NODE_MAP: {
        QVariantMap map;
        for (int i = 0; i < node->u.list->num; ++i)
            map.insert(QString::fromUtf8(node->u.list->keys[i]), nodeToVariant(&node->u.list->values[i]));
        return map;
    }
    case MPV_FORMAT_BYTE_ARRAY:
        return QByteArray(static_cast<const char *>(node->u.ba->data), qsizetype(node->u.ba->size));
    default: return {};
    }
}

QImage screenshotNodeToImage(const mpv_node *node)
{
    if (!node || node->format != MPV_FORMAT_NODE_MAP)
        return {};
    qint64 w = 0, h = 0, stride = 0;
    QByteArray format;
    const mpv_byte_array *data = nullptr;
    for (int i = 0; i < node->u.list->num; ++i) {
        const QByteArray key(node->u.list->keys[i]);
        const mpv_node &v = node->u.list->values[i];
        if (key == "w" && v.format == MPV_FORMAT_INT64)
            w = v.u.int64;
        else if (key == "h" && v.format == MPV_FORMAT_INT64)
            h = v.u.int64;
        else if (key == "stride" && v.format == MPV_FORMAT_INT64)
            stride = v.u.int64;
        else if (key == "format" && v.format == MPV_FORMAT_STRING)
            format = v.u.string;
        else if (key == "data" && v.format == MPV_FORMAT_BYTE_ARRAY)
            data = v.u.ba;
    }
    if (!data || w <= 0 || h <= 0 || stride < w * 4 || qint64(data->size) < stride * h)
        return {};
    // bgr0 and bgra are B, G, R, X/A in memory: QImage's RGB32 / ARGB32 on little endian
    const QImage::Format fmt = format == "bgra" ? QImage::Format_ARGB32 : QImage::Format_RGB32;
    return QImage(static_cast<const uchar *>(data->data), int(w), int(h), int(stride), fmt).copy();
}

} // namespace mitemite
