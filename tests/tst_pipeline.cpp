// ImagePipeline: fit decode, EXIF rotation, LRU by bytes, stale prefetch dropping, tiles, provider ids
#include "ByteLruCache.h"
#include "ImageMeta.h"
#include "ImagePipeline.h"
#include "MiteMiteImageProvider.h"
#include "testutil.h"

#include <QBuffer>
#include <QQuickTextureFactory>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "VipsInclude.h"

using mitemite::ImagePipeline;

// what the pipeline URLs start with; the provider gets the rest
static const QString kPrefix = QStringLiteral("image://mitemite/");

class TstPipeline : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;

    QString img(int i) const { return m_tmp.filePath(QStringLiteral("p%1.png").arg(i)); }

    static QImage fitBlocking(ImagePipeline &p, const QString &path, QSize target)
    {
        QImage out;
        QString err;
        std::atomic_bool done{false};
        p.requestFit(path, target, [&](const QImage &i, const QString &e) {
            out = i;
            err = e;
            done = true;
        });
        if (!QTest::qWaitFor([&] { return done.load(); }, 10000))
            qWarning("timed out");
        return out;
    }

    // JPEG whose EXIF block has Make "Mite" and a 160x120 thumbnail in IFD1
    static QByteArray jpegWithExifThumb()
    {
        auto encode = [](const QImage &img) {
            QByteArray b;
            QBuffer buf(&b);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "JPEG", 80);
            return b;
        };
        QImage big(600, 400, QImage::Format_RGB32), small(160, 120, QImage::Format_RGB32);
        big.fill(Qt::darkCyan);
        small.fill(Qt::yellow);
        const QByteArray main = encode(big), thumb = encode(small);
        QByteArray t("II*\0", 4);
        auto u16 = [&](int v) { t.append(char(v & 0xff)).append(char((v >> 8) & 0xff)); };
        auto u32 = [&](quint32 v) { u16(int(v & 0xffff)); u16(int(v >> 16)); };
        auto entry = [&](int tag, int type, quint32 count, quint32 value) { u16(tag); u16(type); u32(count); u32(value); };
        u32(8);
        u16(1); // IFD0 at 8: Make -> 26, next IFD -> 32
        entry(0x010F, 2, 5, 26);
        u32(32);
        t.append("Mite\0\0", 6);
        u16(3); // IFD1 at 32: compression JPEG, thumbnail at 74
        entry(0x0103, 3, 1, 6);
        entry(0x0201, 4, 1, 74);
        entry(0x0202, 4, 1, quint32(thumb.size()));
        u32(0);
        t.append(thumb);
        const QByteArray payload = QByteArray("Exif\0\0", 6) + t;
        QByteArray app1("\xff\xe1", 2);
        const int len = payload.size() + 2;
        app1.append(char(len >> 8)).append(char(len & 0xff)).append(payload);
        return main.left(2) + app1 + main.mid(2);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        for (int i = 0; i < 24; ++i)
            QVERIFY(testutil::writeImage(img(i), 1600, 1200, QColor::fromHsv(i * 15, 200, 200)));
    }

    void lruEvictsByBytes()
    {
        mitemite::ByteLruCache<int, QByteArray> c(100);
        c.insert(1, "a", 40);
        c.insert(2, "b", 40);
        QVERIFY(c.find(1)); // 1 is now most recent
        c.insert(3, "c", 40);
        QVERIFY(c.contains(1));
        QVERIFY(!c.contains(2));
        QVERIFY(c.contains(3));
        QCOMPARE(c.bytes(), 80);
        c.insert(4, "too big", 500);
        QVERIFY(!c.contains(4));
        c.setMaxBytes(40);
        QCOMPARE(c.size(), 1);
        QVERIFY(c.contains(3));
    }

    void fitNoUpscale()
    {
        ImagePipeline p;
        const QImage small = fitBlocking(p, img(0), QSize(4000, 4000));
        QCOMPARE(small.size(), QSize(1600, 1200));
        p.clearCache();
        const QImage fit = fitBlocking(p, img(0), QSize(800, 800));
        QCOMPARE(fit.size(), QSize(800, 600));
        QVERIFY(!p.cachedFit(img(0), QSize(800, 800)).isNull());
        QVERIFY(p.cachedFit(img(0), QSize(1000, 1000)).isNull());
        QVERIFY(p.lastDecodeMs() > 0);
    }

    void exifRotation()
    {
        // 400x200 landscape tagged orientation 6 (rotate 90 CW) shows as 200x400
        const QString src = m_tmp.filePath("rot.jpg");
        VipsImage *black = nullptr;
        QVERIFY(vips_black(&black, 400, 200, "bands", 3, nullptr) == 0);
        vips_image_set_int(black, VIPS_META_ORIENTATION, 6);
        QVERIFY(vips_jpegsave(black, src.toUtf8().constData(), nullptr) == 0);
        g_object_unref(black);
        ImagePipeline p;
        QCOMPARE(p.sourceSize(src), QSize(200, 400));
        QCOMPARE(fitBlocking(p, src, QSize(1000, 1000)).size(), QSize(200, 400));
    }

    void cacheLimitEvicts()
    {
        ImagePipeline p;
        p.setCacheLimitBytes(16LL * 1024 * 1024); // fit cache gets 12 MiB: about 1.5 images of 1600x1200x4
        fitBlocking(p, img(1), QSize(2000, 2000));
        fitBlocking(p, img(2), QSize(2000, 2000));
        fitBlocking(p, img(3), QSize(2000, 2000));
        QVERIFY(p.cacheBytes() <= 16LL * 1024 * 1024);
        QVERIFY(!p.cachedFit(img(3)).isNull());
        QVERIFY(p.cachedFit(img(1)).isNull());
    }

    void staleFocusIsDropped()
    {
        ImagePipeline p;
        p.setTargetSize(QSize(1600, 1200));
        QStringList decodedPaths;
        std::mutex m;
        connect(
            &p, &ImagePipeline::decoded, &p,
            [&](const QString &path, double, bool) {
                std::lock_guard l(m);
                decodedPaths << path;
            },
            Qt::DirectConnection);
        // Skipping fast: each focus replaces the previous five
        const quint64 gen0 = p.generation();
        for (int base = 4; base < 24; base += 5)
            p.setFocus({img(base), img(base + 1), img(base - 1), img(base + 2), img(base - 2)});
        QCOMPARE(p.generation(), gen0 + 4);
        QVERIFY(p.waitIdle());
        const QStringList last{img(19), img(20), img(18), img(21), img(17)};
        for (const QString &path : last)
            QVERIFY2(!p.cachedFit(path).isNull(), qPrintable(path));
        std::lock_guard l(m);
        // Only what a worker had already picked up from older focuses may have been decoded
        QVERIFY2(decodedPaths.size() < 20, qPrintable(QString::number(decodedPaths.size())));
    }

    void tiles()
    {
        const QString src = m_tmp.filePath("tile.png");
        QVERIFY(testutil::writeImage(src, 1200, 1000, Qt::green));
        ImagePipeline p;
        QCOMPARE(p.levelForZoom(2.0), 0);
        QCOMPARE(p.levelForZoom(0.5), 1);
        QCOMPARE(p.levelForZoom(0.3), 1);
        QCOMPARE(p.levelForZoom(0.2), 2);
        const QVariantMap l1 = p.levelInfo(src, 1);
        QCOMPARE(l1.value("width").toInt(), 600);
        QCOMPARE(l1.value("cols").toInt(), 2);
        QImage tile;
        std::atomic_bool done{false};
        p.requestTile(src, 0, 1, 1, [&](const QImage &i, const QString &) {
            tile = i;
            done = true;
        });
        QVERIFY(QTest::qWaitFor([&] { return done.load(); }, 10000));
        QCOMPARE(tile.size(), QSize(512, 488));
        QCOMPARE(QColor(tile.pixel(10, 10)), QColor(Qt::green));
        done = false;
        p.requestTile(src, 1, 1, 0, [&](const QImage &i, const QString &) {
            tile = i;
            done = true;
        });
        QVERIFY(QTest::qWaitFor([&] { return done.load(); }, 10000));
        QCOMPARE(tile.size(), QSize(88, 500));
    }

    void providerIds()
    {
        const QString path = QStringLiteral("/tmp/a b/100% 测试#?.png");
        QCOMPARE(mitemite::decodePathId(mitemite::encodePathId(path)), path);
        ImagePipeline p;
        QVERIFY(p.fitUrl(path).startsWith(kPrefix));
        const QString fit = p.fitUrl(path).mid(kPrefix.size());
        auto req = mitemite::parseProviderId(fit);
        QCOMPARE(req.kind, mitemite::ProviderRequest::Fit);
        QCOMPARE(req.path, path);
        req = mitemite::parseProviderId(p.tileUrl(path, 2, 3, 4).mid(kPrefix.size()));
        QCOMPARE(req.kind, mitemite::ProviderRequest::Tile);
        QCOMPARE(req.level, 2);
        QCOMPARE(req.tx, 3);
        QCOMPARE(req.ty, 4);
        QCOMPARE(mitemite::parseProviderId("fit/!!!").kind, mitemite::ProviderRequest::Invalid);
        req = mitemite::parseProviderId(p.exifUrl(path).mid(kPrefix.size()));
        QCOMPARE(req.kind, mitemite::ProviderRequest::Exif);
        QCOMPARE(req.path, path);
        req = mitemite::parseProviderId(p.frameUrl(path, 12.3456, 176).mid(kPrefix.size()));
        QCOMPARE(req.kind, mitemite::ProviderRequest::Frame);
        QCOMPARE(req.path, path);
        QCOMPARE(req.width, 176);
        QCOMPARE(req.seconds, 12.346);
        QCOMPARE(mitemite::parseProviderId("frame/-5/176/" + mitemite::encodePathId(path)).kind, mitemite::ProviderRequest::Invalid);
        req = mitemite::parseProviderId(p.thumbUrl(path).mid(kPrefix.size()));
        QCOMPARE(req.kind, mitemite::ProviderRequest::Thumb);
        QVERIFY(!req.urgent);
        req = mitemite::parseProviderId(p.previewUrl(path).mid(kPrefix.size()));
        QCOMPARE(req.kind, mitemite::ProviderRequest::Thumb);
        QVERIFY(req.urgent);
        QCOMPARE(req.path, path);
    }

    void exifThumbnailAndMetadata()
    {
        const QString jpg = m_tmp.filePath(QStringLiteral("exif.jpg"));
        QVERIFY(testutil::touch(jpg, jpegWithExifThumb()));
        const QImage thumb = mitemite::decoder::exifThumbnail(jpg);
        QCOMPARE(thumb.size(), QSize(160, 120));
        QVERIFY(mitemite::decoder::exifThumbnail(img(1)).isNull()); // PNG without EXIF
        const QVariantMap m = mitemite::decoder::metadata(jpg);
        QCOMPARE(m.value("width").toInt(), 600);
        QCOMPARE(m.value("height").toInt(), 400);
        QCOMPARE(m.value("format").toString(), QStringLiteral("JPEG"));
        QCOMPARE(m.value("camera").toString(), QStringLiteral("Mite"));
        ImagePipeline p;
        QVERIFY(p.hasExifThumbnail(jpg));
        QVERIFY(!p.hasExifThumbnail(img(1)));
        QVERIFY(!p.hasFit(img(2)));
        fitBlocking(p, img(2), {});
        QVERIFY(p.hasFit(img(2)));
    }

    void providerResponse()
    {
        ImagePipeline p;
        mitemite::MiteMiteImageProvider provider(&p, nullptr);
        QQuickImageResponse *r = provider.requestImageResponse(p.fitUrl(img(5)).mid(kPrefix.size()), QSize(400, 400));
        QSignalSpy finished(r, &QQuickImageResponse::finished);
        QVERIFY(finished.wait(10000));
        std::unique_ptr<QQuickTextureFactory> f(r->textureFactory());
        QCOMPARE(f->image().size(), QSize(400, 300));
        QVERIFY(r->errorString().isEmpty());
        delete r;
    }

    // Qt waits for finished() after it cancels a response; it comes once, even if the decode lands too
    void cancelledResponseFinishes()
    {
        ImagePipeline p;
        mitemite::MiteMiteImageProvider provider(&p, nullptr);
        QQuickImageResponse *r = provider.requestImageResponse(p.fitUrl(img(6)).mid(kPrefix.size()), QSize(400, 400));
        QSignalSpy finished(r, &QQuickImageResponse::finished);
        r->cancel();
        QVERIFY(finished.wait(5000));
        QTest::qWait(300);
        QCOMPARE(finished.count(), 1);
        delete r;
    }
};

QTEST_MAIN(TstPipeline)
#include "tst_pipeline.moc"
