#include "ImageMeta.h"

#include <QFile>
#include <QTransform>

#include "VipsInclude.h"

namespace mitemite::decoder {
namespace {

// Header-only open; the pixels are never read
VipsImage *openHeader(const QString &path)
{
    VipsImage *img = vips_image_new_from_file(QFile::encodeName(path).constData(), nullptr);
    if (!img)
        vips_error_clear();
    return img;
}

// "1/200 (0.005 sec, Rational, 1 components, 8 bytes)" -> "1/200 (0.005 sec"; the plain value before the details
QString exifField(VipsImage *img, const char *name)
{
    if (!vips_image_get_typeof(img, name))
        return {};
    char *raw = nullptr;
    if (vips_image_get_as_string(img, name, &raw) != 0)
        return {};
    QString s = QString::fromUtf8(raw).trimmed();
    g_free(raw);
    const qsizetype paren = s.indexOf(QStringLiteral(" ("));
    if (paren > 0) {
        const QString inner = s.mid(paren + 2).section(u',', 0, 0);
        s = s.left(paren);
        // keep a readable form libexif computed, like "f/2.8" or "1/200 sec."
        if (inner.contains(u'/') || inner.contains(QStringLiteral("sec")) || inner.contains(QStringLiteral("mm")))
            s = inner;
    }
    return s.trimmed();
}

QImage upright(const QImage &img, int orientation)
{
    QTransform t;
    switch (orientation) {
    case 2: return img.mirrored(true, false);
    case 3: t.rotate(180); break;
    case 4: return img.mirrored(false, true);
    case 5: return img.transformed(QTransform().rotate(90)).mirrored(true, false);
    case 6: t.rotate(90); break;
    case 7: return img.transformed(QTransform().rotate(-90)).mirrored(true, false);
    case 8: t.rotate(-90); break;
    default: return img;
    }
    return img.transformed(t);
}

} // namespace

QImage exifThumbnail(const QString &path)
{
    VipsImage *img = openHeader(path);
    if (!img)
        return {};
    QImage out;
    const void *data = nullptr;
    size_t len = 0;
    if (vips_image_get_typeof(img, "jpeg-thumbnail-data") &&
        vips_image_get_blob(img, "jpeg-thumbnail-data", &data, &len) == 0 && len > 0) {
        out = QImage::fromData(static_cast<const uchar *>(data), int(len), "JPEG");
        int orientation = 1;
        if (vips_image_get_typeof(img, VIPS_META_ORIENTATION))
            vips_image_get_int(img, VIPS_META_ORIENTATION, &orientation);
        if (!out.isNull())
            out = upright(out, orientation);
    }
    g_object_unref(img);
    return out;
}

bool hasExifThumbnail(const QString &path)
{
    VipsImage *img = openHeader(path);
    if (!img)
        return false;
    const bool has = vips_image_get_typeof(img, "jpeg-thumbnail-data") != 0;
    g_object_unref(img);
    return has;
}

QVariantMap metadata(const QString &path)
{
    QVariantMap m;
    VipsImage *img = openHeader(path);
    if (!img)
        return m;
    int orientation = 1;
    if (vips_image_get_typeof(img, VIPS_META_ORIENTATION))
        vips_image_get_int(img, VIPS_META_ORIENTATION, &orientation);
    const bool swap = orientation >= 5 && orientation <= 8;
    m[QStringLiteral("width")] = swap ? img->Ysize : img->Xsize;
    m[QStringLiteral("height")] = swap ? img->Xsize : img->Ysize;
    const char *loader = nullptr;
    if (vips_image_get_string(img, VIPS_META_LOADER, &loader) == 0 && loader)
        m[QStringLiteral("format")] = QString::fromUtf8(loader).remove(QStringLiteral("load")).toUpper();
    const QString make = exifField(img, "exif-ifd0-Make");
    const QString model = exifField(img, "exif-ifd0-Model");
    const QString camera = model.startsWith(make) ? model : (make + u' ' + model).trimmed();
    const std::pair<const char *, QString> fields[] = {
        {"exif-ifd2-LensModel", QStringLiteral("lens")},
        {"exif-ifd2-ExposureTime", QStringLiteral("exposure")},
        {"exif-ifd2-FNumber", QStringLiteral("aperture")},
        {"exif-ifd2-ISOSpeedRatings", QStringLiteral("iso")},
        {"exif-ifd2-FocalLength", QStringLiteral("focal")},
        {"exif-ifd2-DateTimeOriginal", QStringLiteral("taken")},
        {"exif-ifd0-Software", QStringLiteral("software")},
    };
    if (!camera.isEmpty())
        m[QStringLiteral("camera")] = camera;
    for (const auto &[name, key] : fields) {
        const QString v = exifField(img, name);
        if (!v.isEmpty())
            m[key] = v;
    }
    g_object_unref(img);
    return m;
}

} // namespace mitemite::decoder
