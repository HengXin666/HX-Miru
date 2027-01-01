// libmpv loads, reports duration and tracks headless; enforced options hold; MpvItem compiles and constructs
#include "MpvCore.h"
#include "MpvItem.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <mpv/client.h>
#include <mpv/render.h>

#include <memory>

class TstMpv : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString m_video;

    static QString prop(mitemite::MpvCore &core, const char *name)
    {
        char *v = mpv_get_property_string(core.handle().get(), name);
        const QString out = v ? QString::fromUtf8(v) : QString();
        mpv_free(v);
        return out;
    }
    // glsl-shaders as a list: mpv prints path lists joined by ':' on some versions and ',' on others (CI's)
    static QStringList shaders(mitemite::MpvCore &core)
    {
        return prop(core, "glsl-shaders").split(QRegularExpression("[:,]"), Qt::SkipEmptyParts);
    }

    mitemite::MpvOptions headless() const
    {
        mitemite::MpvOptions o;
        o.headless = true;
        return o;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        m_video = m_tmp.filePath("tiny.mp4");
        if (!testutil::makeVideo(m_video, 1.0))
            m_video.clear();
    }

    void enforcedOptions()
    {
        mitemite::MpvCore core(headless());
        QVERIFY(core.isValid());
        QCOMPARE(prop(core, "sub-ass-override"), QStringLiteral("no"));
        QCOMPARE(prop(core, "sub-auto"), QStringLiteral("fuzzy"));
        QCOMPARE(prop(core, "hwdec"), QStringLiteral("auto-safe"));
        QCOMPARE(prop(core, "keep-open"), QStringLiteral("yes"));
        QCOMPARE(prop(core, "resume-playback"), QStringLiteral("no"));
        QCOMPARE(prop(core, "save-position-on-quit"), QStringLiteral("no"));
        QVERIFY(!QFileInfo::exists(m_tmp.filePath("state/watch_later")));
    }

    // The resume position is the app's own (progress.json): a user's mpv.conf cannot turn mpv's watch_later back on
    void userConfigCannotResume()
    {
        QDir().mkpath(m_tmp.filePath("mpvcfg"));
        QVERIFY(testutil::touch(m_tmp.filePath("mpvcfg/mpv.conf"), "save-position-on-quit=yes\nresume-playback=yes\n"));
        mitemite::MpvOptions o;
        o.configDir = m_tmp.filePath("mpvcfg");
        o.extraConfig = m_tmp.filePath("mpvcfg/mpv.conf"); // the app's own extra file may not either
        mitemite::MpvCore core(o);
        QVERIFY(core.isValid());
        QCOMPARE(prop(core, "resume-playback"), QStringLiteral("no"));
        QCOMPARE(prop(core, "save-position-on-quit"), QStringLiteral("no"));
    }

    // Watched to the end, switched away and opened again: it starts at the beginning (was: mpv's watch_later put it
    // back at the end, where keep-open paused it and 自动连播 jumped on), and no watch_later file is written
    void reopenStartsAtTheBeginning()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        const QString longer = m_tmp.filePath("three.mp4");
        QVERIFY(testutil::makeVideo(longer, 3.0));
        mitemite::MpvCore core(headless());
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(longer);
        QVERIFY(loaded.wait(10000));
        core.seek(2.6);
        QTRY_VERIFY_WITH_TIMEOUT(core.position() > 2.4, 5000);
        core.load(m_video);
        QVERIFY(loaded.wait(10000));
        core.load(longer);
        QVERIFY(loaded.wait(10000));
        QTRY_VERIFY_WITH_TIMEOUT(core.duration() > 2.5, 5000);
        QVERIFY2(core.position() < 1.0, qPrintable(QString::number(core.position())));
        core.stop();
        QTest::qWait(300);
        QVERIFY(!QFileInfo::exists(m_tmp.filePath("state/watch_later")));
    }

    // keep-open pauses on the last frame at the end: mpv sends no end-file (eof), only eof-reached. The player has
    // to save 已看完 on eof-reached; waiting for end-file left the last periodic save (9.84 s of 12) as the resume
    // point, and the next open continued near the end. Opened again after the end, it starts at 0
    void keepOpenEndIsEofReachedNotEndFile()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        mitemite::MpvCore core(headless());
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        QSignalSpy ended(&core, &mitemite::MpvCore::endFile);
        core.load(m_video);
        QVERIFY(loaded.wait(10000));
        core.setPaused(false);
        QTRY_VERIFY_WITH_TIMEOUT(core.eofReached(), 10000);
        QTest::qWait(300);
        for (const QList<QVariant> &e : std::as_const(ended))
            QVERIFY2(e.value(0).toString() != QStringLiteral("eof"), "keep-open sent end-file eof");
        QVERIFY(core.paused());
        QVERIFY2(core.position() > core.duration() - 0.2,
                 qPrintable(QStringLiteral("%1 of %2").arg(core.position()).arg(core.duration())));

        core.stop();
        mitemite::MpvCore again(headless());
        QSignalSpy loadedAgain(&again, &mitemite::MpvCore::fileLoaded);
        again.load(m_video);
        QVERIFY(loadedAgain.wait(10000));
        QVERIFY2(again.position() < 0.2, qPrintable(QString::number(again.position())));
        QVERIFY(!QFileInfo::exists(m_tmp.filePath("state/watch_later")));
    }

    // The display size changes once per file, width and height together, rotation applied: a window fitted on the
    // first change never sees a mixed size (was: dwidth then dheight, e.g. 320x360 between 640x360 and 320x480)
    void videoSizeChangesAtOnce()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        const QString wide = m_tmp.filePath("wide.mp4");
        const QString tall = m_tmp.filePath("tall.mp4");
        const QString turned = m_tmp.filePath("turned.mp4");
        for (auto [file, size] : {std::pair{wide, "640x360"}, std::pair{tall, "320x480"}}) {
            QProcess ff;
            ff.start("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i", QString("testsrc=size=%1:rate=25:duration=1").arg(size),
                                "-pix_fmt", "yuv420p", file});
            QVERIFY(ff.waitForFinished(30000) && ff.exitCode() == 0);
        }
        QProcess rot;
        rot.start("ffmpeg", {"-v", "error", "-y", "-display_rotation", "90", "-i", wide, "-c", "copy", turned});
        QVERIFY(rot.waitForFinished(30000) && rot.exitCode() == 0);

        mitemite::MpvCore core(headless());
        QList<QSize> seen;
        connect(&core, &mitemite::MpvCore::videoSizeChanged, this, [&] { seen << core.videoSize(); });
        core.load(wide);
        QTRY_COMPARE_WITH_TIMEOUT(core.videoSize(), QSize(640, 360), 10000);
        core.load(tall);
        QTRY_COMPARE_WITH_TIMEOUT(core.videoSize(), QSize(320, 480), 10000);
        core.load(turned);
        QTRY_COMPARE_WITH_TIMEOUT(core.videoSize(), QSize(360, 640), 10000);
        for (const QSize &s : std::as_const(seen))
            QVERIFY2(s.isEmpty() || s == QSize(640, 360) || s == QSize(320, 480) || s == QSize(360, 640),
                     qPrintable(QString("mixed size %1x%2").arg(s.width()).arg(s.height())));
    }

    void parsesMpvConf()
    {
        const auto opts = mitemite::parseMpvConf(QStringLiteral(
            "# enhancement\n\n  vf = \"lavfi=[hqdn3d]\"\n--glsl-shaders=~~/a.glsl\ninterpolation\n  # done\n"));
        QCOMPARE(opts.size(), 3);
        QCOMPARE(opts[0].first, QByteArray("vf"));
        QCOMPARE(opts[0].second, QByteArray("lavfi=[hqdn3d]"));
        QCOMPARE(opts[1].first, QByteArray("glsl-shaders"));
        QCOMPARE(opts[1].second, QByteArray("~~/a.glsl"));
        QCOMPARE(opts[2], std::pair(QByteArray("interpolation"), QByteArray("yes")));
    }

    void extraConfigAppliesBelowEnforced()
    {
        const QString conf = m_tmp.filePath("extra.conf");
        QFile f(conf);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("contrast=10\nkeepaspect=no\n");
        f.close();
        mitemite::MpvOptions o;
        o.loadUserConfig = false;
        o.extraConfig = conf;
        mitemite::MpvCore core(o);
        QVERIFY(core.isValid());
        QCOMPARE(prop(core, "contrast").toDouble(), 10.0); // mpv prints 10 or 10.000000 by version
        QCOMPARE(prop(core, "keepaspect"), QStringLiteral("yes")); // enforced wins
        // headless players (thumbnails, previews) ignore it
        mitemite::MpvOptions h = headless();
        h.extraConfig = conf;
        mitemite::MpvCore quiet(h);
        QCOMPARE(prop(quiet, "contrast").toDouble(), 0.0);
    }

    void loadsAndReportsDuration()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        mitemite::MpvCore core(headless());
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(m_video);
        QVERIFY(loaded.wait(10000));
        QTRY_VERIFY_WITH_TIMEOUT(core.duration() > 0, 5000);
        QVERIFY2(qAbs(core.duration() - 1.0) < 0.1, qPrintable(QString::number(core.duration())));
        QTRY_COMPARE_WITH_TIMEOUT(core.videoTracks().size(), 1, 5000);
        QCOMPARE(core.path(), m_video);
    }

    // 画质横幅 reads what mpv decodes: an HDR10-tagged 4K 60 fps clip announces itself, a tiny SDR one does not
    void qualityBannerFromVideoParams()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        const QString hdr = m_tmp.filePath("hdr10-4k60.mkv");
        QProcess ff;
        ff.start("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=3840x2160:rate=60:duration=0.5",
                            "-vf", "setparams=color_trc=smpte2084:color_primaries=bt2020:colorspace=bt2020nc",
                            "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p10le", hdr});
        QVERIFY(ff.waitForFinished(60000) && ff.exitCode() == 0);

        mitemite::MpvCore core(headless());
        QSignalSpy changed(&core, &mitemite::MpvCore::qualityBannerChanged);
        core.load(hdr);
        QTRY_COMPARE_WITH_TIMEOUT(core.qualityBanner().value("headline").toString(), QString("HDR10"), 10000);
        QCOMPARE(core.qualityBanner().value("tier").toString(), QString("hdr"));
        QCOMPARE(core.qualityBanner().value("tags").toStringList(), (QStringList{"4K", "60 帧"}));
        QCOMPARE(core.playbackSignal().primaries, QString("bt.2020"));
        QVERIFY(changed.count() >= 1);

        core.load(m_video);
        QTRY_COMPARE_WITH_TIMEOUT(core.playbackSignal().size, QSize(64, 48), 10000);
        QVERIFY(core.qualityBanner().isEmpty());
    }

    // Zoomed in, the anime preset runs on the visible part: a crop shader ahead of Anime4K, held while pans stay
    // inside it, with mpv's zoom and pan compensated for it; every shader is a copy that sizes itself by the view.
    // Back at zoom 0, nothing. 对比 saves the original before the chain and splits after it
    void enhancementFollowsTheZoom()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        const QString clip = m_tmp.filePath("1080p.mp4");
        QProcess ff;
        ff.start("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=1920x1080:rate=24:duration=0.5",
                            "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", clip});
        QVERIFY(ff.waitForFinished(60000) && ff.exitCode() == 0);

        using mitemite::enhance::Preset;
        const QSize frame(1920, 1080);
        mitemite::MpvCore core(headless());
        core.setEnhanceScreen(frame);
        core.setViewSize(QSizeF(frame));
        core.setEnhance(Preset::Anime);
        core.load(clip);
        QTRY_COMPARE_WITH_TIMEOUT(core.playbackSignal().size, frame, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(core.enhanceInfo().contains("Ctrl+="), 5000); // 1080p on 1080p: nothing to do
        QCOMPARE(prop(core, "glsl-shaders"), QString());

        const mitemite::video::ZoomPan zoomed{1, 0, 0}; // 200% at the centre
        core.setView(zoomed);
        QStringList chain = shaders(core);
        QVERIFY2(QFileInfo(chain.first()).fileName().startsWith("crop-"), qPrintable(chain.join(' ')));
        QVERIFY(QFile::exists(chain.first()));
        QCOMPARE(QFileInfo(chain.at(3)).fileName(), QString("view-Anime4K_Upscale_CNN_x2_M.glsl"));
        const QRect crop = core.enhanceCrop();
        QVERIFY(crop.contains(QRect(480, 270, 960, 540)));
        QVERIFY(crop.width() < 1920);
        const auto mpvView = mitemite::crop::compensate(zoomed, crop, frame);
        // mpv prints the property with its own rounding: compare to a few millionths, not digit for digit
        QVERIFY2(qAbs(prop(core, "video-zoom").toDouble() - mpvView.zoom) < 1e-5, qPrintable(prop(core, "video-zoom")));
        QVERIFY2(core.enhanceInfo().endsWith(QString::fromUtf8("只算可见区域")), qPrintable(core.enhanceInfo()));
        QTRY_VERIFY(core.effects().at(1).state == mitemite::effects::State::On);

        core.setView({1, 0.05, 0}); // a small pan: same crop, mpv's pan moves
        QCOMPARE(core.enhanceCrop(), crop);
        QCOMPARE(shaders(core), chain);

        core.setCompare({true, 960, true, false});
        QTRY_VERIFY_WITH_TIMEOUT(prop(core, "glsl-shaders").contains("mix-main-"), 2000);
        chain = shaders(core);
        QVERIFY(QFileInfo(chain.at(0)).fileName().startsWith("crop-"));
        QCOMPARE(QFileInfo(chain.at(1)).fileName(), QString("orig-main.glsl"));
        QVERIFY(QFileInfo(chain.last()).fileName().startsWith("mix-main-"));
        core.setCompare({true, 960, true, true}); // X held: the original everywhere
        QTRY_VERIFY_WITH_TIMEOUT(prop(core, "glsl-shaders").contains("mix-main-1.000000-l"), 2000);

        core.setCompare({});
        core.setView({});
        QTRY_COMPARE_WITH_TIMEOUT(prop(core, "glsl-shaders"), QString(), 2000);
        QVERIFY(core.enhanceCrop().isEmpty());
        QCOMPARE(prop(core, "video-zoom").toDouble(), 0.0);
    }

    void externalAssTrack()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        const QString ass = m_tmp.filePath("tiny.ja.ass");
        QVERIFY(testutil::touch(
            ass, "[Script Info]\nScriptType: v4.00+\n\n[V4+ Styles]\n"
                 "Format: Name, Fontname, Fontsize, PrimaryColour\nStyle: Default,Arial,20,&H00FFFFFF\n\n"
                 "[Events]\nFormat: Layer, Start, End, Style, Text\n"
                 "Dialogue: 0,0:00:00.00,0:00:01.00,Default,{\\k20}テ{\\k20}スト\n"));
        mitemite::MpvCore core(headless());
        QSignalSpy loaded(&core, &mitemite::MpvCore::fileLoaded);
        core.load(m_video);
        QVERIFY(loaded.wait(10000));
        // sub-auto=fuzzy picks up tiny.ja.ass next to tiny.mp4
        QTRY_VERIFY_WITH_TIMEOUT(!core.subtitleTracks().isEmpty(), 5000);
        const QVariantMap t = core.subtitleTracks().first().toMap();
        QVERIFY(t.value("external").toBool());
        QCOMPARE(t.value("codec").toString(), QStringLiteral("ass"));
    }

    void itemConstructs()
    {
        mitemite::MpvItem item;
        QVERIFY(item.core()->isValid());
        QCOMPARE(item.paused(), false);
        item.setPath(QString());
        QVERIFY(item.subtitleTracks().isEmpty());
    }

    void itemWaitsForRenderContext()
    {
        if (m_video.isEmpty())
            QSKIP("ffmpeg not available to make a test video");
        // without a render context mpv would open the file with no video, so the load waits for one
        mitemite::MpvItem item;
        QSignalSpy loaded(&item, &mitemite::MpvItem::fileLoaded);
        item.setPath(m_video);
        QVERIFY(!loaded.wait(800));
        // the software render API stands in for the GL context the render thread makes on screen
        mpv_render_param params[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)},
                                     {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context *raw = nullptr;
        QCOMPARE(mpv_render_context_create(&raw, item.core()->handle().get(), params), 0);
        // freed before the item, as mpv needs the render context gone before the handle
        std::unique_ptr<mpv_render_context, decltype(&mpv_render_context_free)> ctx(raw, &mpv_render_context_free);
        item.onRendererReady();
        QVERIFY(loaded.wait(5000));
        QCOMPARE(item.path(), m_video);
        QTRY_COMPARE_WITH_TIMEOUT(item.videoTracks().size(), 1, 5000);
    }
};

QTEST_MAIN(TstMpv)
#include "tst_mpv.moc"
