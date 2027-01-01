// The player's error text: mpv's error code (and its logged OS error) to a Chinese title and hint, mpv's text as detail
#include "MpvCore.h"
#include "PlaybackError.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <mpv/client.h>

using mitemite::describePlaybackError;

class TstPlaybackError : public QObject
{
    Q_OBJECT

private slots:
    void mapsCommonErrors_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<QString>("log");
        QTest::addColumn<QString>("title");
        QTest::newRow("format") << int(MPV_ERROR_UNKNOWN_FORMAT) << "" << QString::fromUtf8("无法识别的文件格式");
        QTest::newRow("loading") << int(MPV_ERROR_LOADING_FAILED) << "" << QString::fromUtf8("文件打不开");
        QTest::newRow("missing") << int(MPV_ERROR_LOADING_FAILED)
                                 << "Cannot open file '/v/a.mkv': No such file or directory" << QString::fromUtf8("找不到这个文件");
        QTest::newRow("denied") << int(MPV_ERROR_LOADING_FAILED) << "Cannot open file '/v/a.mkv': Permission denied"
                                << QString::fromUtf8("没有权限读取这个文件");
        QTest::newRow("nothing") << int(MPV_ERROR_NOTHING_TO_PLAY) << "" << QString::fromUtf8("没有能播放的画面或声音");
        QTest::newRow("ao") << int(MPV_ERROR_AO_INIT_FAILED) << "" << QString::fromUtf8("没有可用的音频输出");
        QTest::newRow("vo") << int(MPV_ERROR_VO_INIT_FAILED) << "" << QString::fromUtf8("无法显示画面");
        QTest::newRow("other") << int(MPV_ERROR_GENERIC) << "" << QString::fromUtf8("播放出错");
    }
    void mapsCommonErrors()
    {
        QFETCH(int, code);
        QFETCH(QString, log);
        QFETCH(QString, title);
        const auto e = describePlaybackError(code, log);
        QCOMPARE(e.title, title);
        QVERIFY(!e.hint.isEmpty());
        QVERIFY(e.detail.startsWith(QString::fromUtf8(mpv_error_string(code)))); // mpv's text kept for 详情
        if (!log.isEmpty())
            QVERIFY(e.detail.contains(log));
        QCOMPARE(e.toMap().value("title").toString(), title);
    }

    // A file that is not a video ends with an error the core reports in those words, and the next good file clears it
    void coreReportsAndClears()
    {
        QTemporaryDir tmp;
        const QString fake = tmp.filePath("fake.mkv");
        QVERIFY(testutil::touch(fake, "this is not a video\n"));
        mitemite::MpvOptions o;
        o.headless = true;
        mitemite::MpvCore core(o);
        QSignalSpy failed(&core, &mitemite::MpvCore::errorOccurred);
        core.load(fake);
        QVERIFY(failed.wait(10000));
        QCOMPARE(core.playbackError().title, QString::fromUtf8("无法识别的文件格式"));
        QVERIFY(!core.playbackError().detail.isEmpty());
        const QString good = tmp.filePath("good.mp4");
        if (!testutil::makeVideo(good))
            QSKIP("ffmpeg not available to make a test video");
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(good);
        QVERIFY(loaded.wait(10000));
        QVERIFY(core.playbackError().isEmpty());
    }
};

QTEST_MAIN(TstPlaybackError)
#include "tst_playbackerror.moc"
