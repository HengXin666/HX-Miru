// Decode benchmark: 30 large generated images; first screen-size image, warm next image, fast skipping, peak RSS
#include "ImageDecoder.h"
#include "ImagePipeline.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSemaphore>
#include <QThread>

#include "VipsInclude.h"

#include <sys/resource.h>

#include <algorithm>
#include <cstdio>

namespace {

struct Options
{
    QString dir = QStringLiteral("/tmp/mitemite-bench");
    int count = 30;
    int pngEvery = 5; // every fifth image is a PNG, the rest JPEG
    QSize image{8000, 6000};
    QSize target{2560, 1440};
};

// Noise over a gradient: compresses about as badly as a real photo, so files land near 25 MB
bool generate(const QString &path, QSize size, bool png)
{
    VipsImage *bands[3] = {};
    for (int b = 0; b < 3; ++b)
        if (vips_gaussnoise(&bands[b], size.width(), size.height(), "sigma", png ? 0.6 : 5.0, "mean", 110.0 + 20 * b,
                            "seed", b + int(qHash(path)), nullptr))
            return false;
    VipsImage *joined = nullptr, *grad = nullptr, *sum = nullptr, *out = nullptr;
    bool ok =
        vips_bandjoin(bands, &joined, 3, nullptr) == 0 && vips_xyz(&grad, size.width(), size.height(), nullptr) == 0;
    VipsImage *gx = nullptr;
    ok = ok && vips_extract_band(grad, &gx, 0, nullptr) == 0;
    VipsImage *gxs = nullptr;
    ok = ok && vips_linear1(gx, &gxs, 40.0 / size.width(), 0.0, nullptr) == 0;
    ok = ok && vips_add(joined, gxs, &sum, nullptr) == 0 && vips_cast_uchar(sum, &out, nullptr) == 0;
    const QByteArray file = path.toUtf8();
    ok = ok && (png ? vips_pngsave(out, file.constData(), "compression", 6, nullptr)
                    : vips_jpegsave(out, file.constData(), "Q", 95, nullptr)) == 0;
    for (VipsImage *i : {bands[0], bands[1], bands[2], joined, grad, gx, gxs, sum, out})
        if (i)
            g_object_unref(i);
    return ok;
}

QStringList ensureImages(const Options &o)
{
    QDir().mkpath(o.dir);
    QStringList paths;
    for (int i = 0; i < o.count; ++i) {
        const bool png = o.pngEvery > 0 && i % o.pngEvery == o.pngEvery - 1;
        const QString p = QDir(o.dir).filePath(QStringLiteral("img%1.%2").arg(i + 1).arg(png ? "png" : "jpg"));
        if (!QFileInfo::exists(p) && !generate(p, o.image, png))
            qFatal("cannot generate %s: %s", qPrintable(p), vips_error_buffer());
        paths << p;
    }
    return paths;
}

double waitFit(mitemite::ImagePipeline &p, const QString &path, QSize target)
{
    QSemaphore done;
    QElapsedTimer t;
    t.start();
    p.requestFit(path, target, [&](const QImage &, const QString &) { done.release(); });
    done.acquire();
    return double(t.nsecsElapsed()) / 1e6;
}

struct Stats
{
    double median = 0, p95 = 0, max = 0;
};

Stats stats(QList<double> v)
{
    if (v.isEmpty())
        return {};
    std::sort(v.begin(), v.end());
    return {v[v.size() / 2], v[std::min<qsizetype>(v.size() - 1, qsizetype(v.size() * 0.95))], v.last()};
}

long peakRssMb()
{
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return u.ru_maxrss / 1024;
}

void row(const char *name, const Stats &s, int n)
{
    std::printf("| %-44s | %4d | %9.2f | %9.2f | %9.2f |\n", name, n, s.median, s.p95, s.max);
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Options o;
    if (argc > 1)
        o.count = std::max(5, atoi(argv[1]));
    mitemite::decoder::init();
    const QStringList paths = ensureImages(o);
    qint64 totalBytes = 0;
    for (const QString &p : paths)
        totalBytes += QFileInfo(p).size();

    // (a) cold: every image decoded once straight to screen size, nothing cached
    QList<double> coldJpg, coldPng;
    for (const QString &p : paths)
        (p.endsWith(u"png") ? coldPng : coldJpg) << mitemite::decoder::decodeFit(p, o.target).ms;

    // (b) viewer stepping forward with the ±2 prefetch done before each key press
    mitemite::ImagePipeline pipe;
    pipe.setTargetSize(o.target);
    const double first = waitFit(pipe, paths[0], o.target);
    QList<double> warm;
    for (int i = 0; i + 1 < paths.size(); ++i) {
        pipe.setFocus({paths[i], paths[i + 1], i > 0 ? paths[i - 1] : QString(),
                       i + 2 < paths.size() ? paths[i + 2] : QString(), i > 1 ? paths[i - 2] : QString()});
        pipe.waitIdle();
        warm << waitFit(pipe, paths[i + 1], o.target);
    }

    // (c) holding the arrow key: a step every 150 ms, prefetch racing the user
    pipe.clearCache();
    QList<double> fast;
    for (int i = 0; i < paths.size(); ++i) {
        QElapsedTimer step;
        step.start();
        pipe.setFocus({paths[i], i + 1 < paths.size() ? paths[i + 1] : QString(), i > 0 ? paths[i - 1] : QString(),
                       i + 2 < paths.size() ? paths[i + 2] : QString(), i > 1 ? paths[i - 2] : QString()});
        fast << waitFit(pipe, paths[i], o.target);
        const qint64 left = 150 - step.elapsed();
        if (left > 0)
            QThread::msleep(left);
    }
    pipe.waitIdle();

    std::printf("images: %d (%lld MB total, %dx%d, JPEG Q95 + every %dth PNG), target %dx%d, decode threads: %d\n\n",
                int(paths.size()), totalBytes / (1024 * 1024), o.image.width(), o.image.height(), o.pngEvery,
                o.target.width(), o.target.height(), std::clamp(QThread::idealThreadCount() / 2, 2, 4));
    std::printf("| %-44s | %4s | %9s | %9s | %9s |\n", "measure (ms)", "n", "median", "p95", "max");
    std::printf("|%s|------|-----------|-----------|-----------|\n", QByteArray(46, '-').constData());
    row("(a) cold decode to screen size, JPEG", stats(coldJpg), int(coldJpg.size()));
    row("(a) cold decode to screen size, PNG", stats(coldPng), int(coldPng.size()));
    row("(a) first image via pipeline (cold)", Stats{first, first, first}, 1);
    row("(b) next image, prefetch warm", stats(warm), int(warm.size()));
    row("(b') next image, key held (150 ms/step)", stats(fast), int(fast.size()));
    std::printf("\npeak RSS: %ld MB; pipeline cache at end: %lld MB of %lld MB\n", peakRssMb(),
                pipe.cacheBytes() / (1024 * 1024), pipe.cacheLimitBytes() / (1024 * 1024));
    return 0;
}
