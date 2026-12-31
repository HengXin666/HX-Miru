#include "ImageDecoder.h"

#include "MediaTypes.h"

#include <QColorSpace>
#include <QElapsedTimer>
#include <QFile>
#include <QImageReader>
#include <QStringList>

#include "VipsInclude.h"

#include <list>
#include <mutex>

namespace mitemite::decoder {
namespace {

struct VipsRef
{
    VipsImage *p = nullptr;
    VipsRef() = default;
    explicit VipsRef(VipsImage *img) : p(img) {}
    VipsRef(const VipsRef &) = delete;
    VipsRef &operator=(const VipsRef &) = delete;
    VipsRef(VipsRef &&o) noexcept : p(std::exchange(o.p, nullptr)) {}
    VipsRef &operator=(VipsRef &&o) noexcept
    {
        std::swap(p, o.p);
        return *this;
    }
    ~VipsRef()
    {
        if (p)
            g_object_unref(p);
    }
    // Replaces p with the result of an operation that wrote into out; false on failure
    // out is a reference so it is read after the operation, whatever order the compiler evaluates arguments in
    bool step(int rc, VipsImage *const &out)
    {
        if (rc != 0)
            return false;
        *this = VipsRef(out);
        return true;
    }
};

QString takeVipsError()
{
    QString msg = QString::fromUtf8(vips_error_buffer()).trimmed();
    vips_error_clear();
    return msg;
}

QByteArray nativePath(const QString &path)
{
    return QFile::encodeName(path);
}

bool swapsAxes(int orientation)
{
    return orientation >= 5 && orientation <= 8;
}

int orientationOf(VipsImage *img)
{
    int o = 1;
    if (vips_image_get_typeof(img, VIPS_META_ORIENTATION))
        vips_image_get_int(img, VIPS_META_ORIENTATION, &o);
    return o;
}

// Embedded ICC to sRGB, then 8-bit sRGB with 4 bands so rows are aligned for QImage and the GPU
bool toDisplayRgba(VipsRef &img, bool iccDone, bool *hasAlpha)
{
    if (!iccDone && vips_image_get_typeof(img.p, VIPS_META_ICC_NAME)) {
        VipsImage *out = nullptr;
        if (!img.step(vips_icc_transform(img.p, &out, "srgb", "embedded", TRUE, nullptr), out))
            vips_error_clear(); // a broken profile is shown untransformed
    }
    VipsImage *out = nullptr;
    if (vips_image_guess_interpretation(img.p) != VIPS_INTERPRETATION_sRGB || img.p->Bands < 3) {
        if (!img.step(vips_colourspace(img.p, &out, VIPS_INTERPRETATION_sRGB, nullptr), out))
            return false;
    }
    if (img.p->BandFmt != VIPS_FORMAT_UCHAR && !img.step(vips_cast_uchar(img.p, &out, nullptr), out))
        return false;
    *hasAlpha = img.p->Bands >= 4;
    if (img.p->Bands > 4 && !img.step(vips_extract_band(img.p, &out, 0, "n", 4, nullptr), out))
        return false;
    if (img.p->Bands == 3 && !img.step(vips_bandjoin_const1(img.p, &out, 255.0, nullptr), out))
        return false;
    return img.p->Bands == 4;
}

QImage toQImage(VipsImage *img, bool hasAlpha)
{
    size_t bytes = 0;
    void *mem = vips_image_write_to_memory(img, &bytes);
    if (!mem)
        return {};
    const int w = img->Xsize;
    const int h = img->Ysize;
    return QImage(static_cast<uchar *>(mem), w, h, w * 4, hasAlpha ? QImage::Format_RGBA8888 : QImage::Format_RGBX8888,
                  g_free, mem);
}

DecodeResult decodeWithVips(const QString &path, const QSize &target)
{
    DecodeResult r;
    const ProbeInfo info = probe(path);
    if (!info.ok) {
        r.error = takeVipsError();
        return r;
    }
    r.sourceSize = info.size;
    r.animated = info.pages > 1 && mayBeAnimated(path);
    const bool full =
        !target.isValid() || (info.size.width() <= target.width() && info.size.height() <= target.height());
    const QSize box = full ? info.size : target;
    VipsImage *out = nullptr;
    VipsRef img;
    // vips_thumbnail picks the loader's shrink on load, rotates by EXIF and maps the embedded profile to sRGB
    const int rc = vips_thumbnail(nativePath(path).constData(), &out, box.width(), "height", box.height(), "size",
                                  VIPS_SIZE_DOWN, "export_profile", "srgb", nullptr);
    bool alpha = false;
    if (!img.step(rc, out) || !toDisplayRgba(img, true, &alpha)) {
        r.error = takeVipsError();
        return r;
    }
    r.image = toQImage(img.p, alpha);
    if (r.image.isNull())
        r.error = takeVipsError();
    r.full = full;
    r.viaVips = true;
    return r;
}

DecodeResult decodeWithReader(const QString &path, const QSize &target)
{
    DecodeResult r;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize raw = reader.size();
    const bool swap = reader.transformation().testFlag(QImageIOHandler::TransformationRotate90);
    QSize oriented = swap ? raw.transposed() : raw;
    r.animated = reader.supportsAnimation() && reader.imageCount() > 1;
    if (oriented.isValid() && target.isValid() &&
        (oriented.width() > target.width() || oriented.height() > target.height())) {
        const QSize fit = oriented.scaled(target, Qt::KeepAspectRatio);
        reader.setScaledSize(swap ? fit.transposed() : fit);
    } else {
        r.full = true;
    }
    QImage img = reader.read();
    if (img.isNull()) {
        r.error = reader.errorString();
        return r;
    }
    if (img.colorSpace().isValid() && img.colorSpace() != QColorSpace::SRgb)
        img.convertToColorSpace(QColorSpace::SRgb);
    r.image = img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_RGBA8888 : QImage::Format_RGBX8888);
    r.sourceSize = oriented.isValid() ? oriented : img.size();
    return r;
}

// Opened, rotated, colour managed images per (path, level), so panning a zoomed image does not reopen it
struct RegionSource
{
    QString path;
    int level = 0;
    VipsRef image;
    bool alpha = false;
};

std::mutex g_regionMutex;
std::list<std::shared_ptr<RegionSource>> g_regionSources;
constexpr size_t kMaxRegionSources = 2;

bool openRegionSource(const QString &path, int level, RegionSource *src)
{
    const QByteArray file = nativePath(path);
    const char *loader = vips_foreign_find_load(file.constData());
    if (!loader)
        return false;
    const QByteArray name(loader);
    VipsImage *out = nullptr;
    int shrinkLeft = 1 << level;
    int rc = 0;
    if (name.contains("Jpeg") && level > 0) {
        const int shrink = std::min(shrinkLeft, 8);
        rc = vips_jpegload(file.constData(), &out, "shrink", shrink, "access", VIPS_ACCESS_RANDOM, nullptr);
        shrinkLeft /= shrink;
    } else {
        out = vips_image_new_from_file(file.constData(), "access", VIPS_ACCESS_RANDOM, nullptr);
        rc = out ? 0 : -1;
    }
    VipsRef img;
    if (!img.step(rc, out) || !img.step(vips_autorot(img.p, &out, nullptr), out))
        return false;
    if (shrinkLeft > 1 && !img.step(vips_shrink(img.p, &out, shrinkLeft, shrinkLeft, nullptr), out))
        return false;
    if (!toDisplayRgba(img, false, &src->alpha))
        return false;
    src->path = path;
    src->level = level;
    src->image = std::move(img);
    return true;
}

} // namespace

void init()
{
    static std::once_flag once;
    std::call_once(once, [] {
        if (VIPS_INIT("hx-mitemite") != 0)
            qWarning("libvips init failed: %s", qPrintable(takeVipsError()));
        // Decoded results live in our own caches; vips keeps only a small operation cache
        vips_cache_set_max(64);
        vips_cache_set_max_mem(96 * 1024 * 1024);
    });
}

ProbeInfo probe(const QString &path)
{
    init();
    ProbeInfo info;
    VipsRef img(vips_image_new_from_file(nativePath(path).constData(), nullptr));
    if (!img.p)
        return info;
    QSize size(img.p->Xsize, img.p->Ysize);
    info.pages = std::max(1, vips_image_get_n_pages(img.p));
    if (info.pages > 1 && vips_image_get_typeof(img.p, VIPS_META_PAGE_HEIGHT)) {
        int pageHeight = 0;
        if (vips_image_get_int(img.p, VIPS_META_PAGE_HEIGHT, &pageHeight) == 0 && pageHeight > 0)
            size.setHeight(pageHeight);
    }
    info.size = swapsAxes(orientationOf(img.p)) ? size.transposed() : size;
    info.ok = true;
    return info;
}

DecodeResult decodeFit(const QString &path, const QSize &target)
{
    init();
    QElapsedTimer timer;
    timer.start();
    DecodeResult r = decodeWithVips(path, target);
    if (r.image.isNull()) {
        const QString vipsError = r.error;
        r = decodeWithReader(path, target);
        if (r.image.isNull())
            r.error = vipsError + QStringLiteral("; ") + r.error;
    }
    r.ms = double(timer.nsecsElapsed()) / 1e6;
    return r;
}

QSize levelSize(const QSize &sourceSize, int level)
{
    const int f = 1 << level;
    return {std::max(1, (sourceSize.width() + f - 1) / f), std::max(1, (sourceSize.height() + f - 1) / f)};
}

namespace {

// Opening is lazy in libvips, so the lock covers only the lookup; pixels are computed outside it
std::shared_ptr<RegionSource> regionSource(const QString &path, int level, QString *error)
{
    std::lock_guard lock(g_regionMutex);
    auto it = std::find_if(g_regionSources.begin(), g_regionSources.end(),
                           [&](const auto &s) { return s->path == path && s->level == level; });
    if (it != g_regionSources.end()) {
        g_regionSources.splice(g_regionSources.begin(), g_regionSources, it);
        return g_regionSources.front();
    }
    auto src = std::make_shared<RegionSource>();
    if (!openRegionSource(path, level, src.get())) {
        if (error)
            *error = takeVipsError();
        return nullptr;
    }
    g_regionSources.push_front(src);
    if (g_regionSources.size() > kMaxRegionSources)
        g_regionSources.pop_back();
    return src;
}

} // namespace

QImage decodeRegion(const QString &path, int level, const QRect &rect, QString *error)
{
    init();
    const std::shared_ptr<RegionSource> src = regionSource(path, level, error);
    if (!src)
        return {};
    const QRect clipped = rect.intersected(QRect(0, 0, src->image.p->Xsize, src->image.p->Ysize));
    if (clipped.isEmpty())
        return {};
    VipsImage *out = nullptr;
    VipsRef area;
    const int rc =
        vips_extract_area(src->image.p, &out, clipped.x(), clipped.y(), clipped.width(), clipped.height(), nullptr);
    if (!area.step(rc, out)) {
        if (error)
            *error = takeVipsError();
        return {};
    }
    return toQImage(area.p, src->alpha);
}

QString backendInfo()
{
    init();
    QStringList found;
    for (const char *loader : {"jpegload", "pngload", "webpload", "gifload", "tiffload", "heifload", "jxlload", "svgload"})
        if (vips_type_find("VipsOperation", loader) != 0)
            found.append(QString::fromLatin1(loader));
    return QStringLiteral("%1, loaders: %2").arg(QString::fromLatin1(vips_version_string()), found.join(u' '));
}

void releaseRegionSources()
{
    std::lock_guard lock(g_regionMutex);
    g_regionSources.clear();
}

} // namespace mitemite::decoder
