// freedesktop thumbnail names, keys and freshness; image and video generation through Thumbnailer
#include "Thumbnailer.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace thumbs = mitemite::thumbs;

class TstThumbnails : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_cache;

private slots:
    void initTestCase()
    {
        QVERIFY(m_cache.isValid());
        qputenv("XDG_CACHE_HOME", m_cache.path().toUtf8());
    }

    void specExample()
    {
        QCOMPARE(thumbs::uriFor("/home/jens/photos/me.png"), QByteArray("file:///home/jens/photos/me.png"));
        QCOMPARE(thumbs::hashFor("/home/jens/photos/me.png"), QStringLiteral("c6ee772d9e49320e97ec29a7eb5b1697"));
    }

    void encodesSpacesAndCjk()
    {
        const QString path = QStringLiteral("/tmp/a b/测试 1.png");
        QCOMPARE(thumbs::uriFor(path), QByteArray("file:///tmp/a%20b/%E6%B5%8B%E8%AF%95%201.png"));
        QCOMPARE(thumbs::hashFor(path), QStringLiteral("2b5ccb282c4aba9e46130718c371f24a"));
    }

    void paths()
    {
        QCOMPARE(thumbs::rootDir(), m_cache.path() + "/thumbnails");
        QCOMPARE(thumbs::thumbnailPath("/home/jens/photos/me.png", thumbs::Flavor::Large),
                 m_cache.path() + "/thumbnails/large/c6ee772d9e49320e97ec29a7eb5b1697.png");
        QCOMPARE(thumbs::flavorFor(100), thumbs::Flavor::Normal);
        QCOMPARE(thumbs::flavorFor(256), thumbs::Flavor::Large);
        QCOMPARE(thumbs::flavorFor(300), thumbs::Flavor::XLarge);
        QCOMPARE(thumbs::flavorFor(2000), thumbs::Flavor::XXLarge);
    }

    void imageThumbnailHasSpecKeys()
    {
        QTemporaryDir media;
        const QString src = media.filePath("big.png");
        QVERIFY(testutil::writeImage(src, 1000, 500, Qt::blue));
        mitemite::Thumbnailer t;
        QImage got;
        QSignalSpy ready(&t, &mitemite::Thumbnailer::thumbnailReady);
        t.request(src, QSize(256, 256), [&](const QImage &img, const QString &) { got = img; });
        QVERIFY(ready.wait(10000));
        QCOMPARE(got.size(), QSize(256, 128));

        const QString tp = thumbs::thumbnailPath(src, thumbs::Flavor::Large);
        QVERIFY(QFile::exists(tp));
        QCOMPARE(QFile::permissions(tp) & (QFileDevice::ReadOther | QFileDevice::ReadGroup),
                 QFileDevice::Permissions());
        const auto keys = thumbs::readPngText(tp);
        QCOMPARE(keys.value("Thumb::URI"), QString::fromLatin1(thumbs::uriFor(src)));
        QCOMPARE(keys.value("Thumb::MTime").toLongLong(), QFileInfo(src).lastModified().toSecsSinceEpoch());
        QCOMPARE(keys.value("Thumb::Size").toLongLong(), QFileInfo(src).size());
        QCOMPARE(QImage(tp).text("Thumb::URI"), keys.value("Thumb::URI")); // what Qt itself wrote
        QVERIFY(thumbs::isFresh(tp, src));

        // A changed file makes the thumbnail stale
        QFile f(src);
        QVERIFY(f.open(QIODevice::Append));
        f.write("junk");
        f.close();
        QVERIFY(!thumbs::isFresh(tp, src));
    }

    void videoThumbnail()
    {
        QTemporaryDir media;
        const QString src = media.filePath("clip.mp4");
        if (!testutil::makeVideo(src, 2.0))
            QSKIP("ffmpeg not available");
        for (auto tool : {mitemite::Thumbnailer::VideoTool::Ffmpeg, mitemite::Thumbnailer::VideoTool::Mpv}) {
            QString error;
            const QImage img = mitemite::Thumbnailer::videoFrame(src, 128, tool, &error);
            QVERIFY2(!img.isNull(), qPrintable(error));
            QVERIFY(img.width() <= 128 && img.height() <= 128);
        }
        QString error;
        const QImage viaCache =
            mitemite::Thumbnailer::loadOrCreate(src, thumbs::Flavor::Normal, mitemite::Thumbnailer::VideoTool::Auto, &error);
        QVERIFY2(!viaCache.isNull(), qPrintable(error));
        QVERIFY(QFile::exists(thumbs::thumbnailPath(src, thumbs::Flavor::Normal)));
    }
};

QTEST_GUILESS_MAIN(TstThumbnails)
#include "tst_thumbnails.moc"
