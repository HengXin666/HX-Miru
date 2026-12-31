// What the bar says about 补帧, 画质增强, 硬解 and 音效: each one checked against what mpv reports, so "on" means
// the filter, shader or decoder is really in use, and "blocked" comes with the reason; then a real headless player
#include "EffectStatus.h"
#include "Interpolation.h"
#include "MpvCore.h"

#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace mitemite;
using namespace mitemite::effects;

namespace {

Readback playing()
{
    Readback r;
    r.loaded = true;
    r.audioTracks = 1;
    r.audioPlaying = true;
    return r;
}

Status of(const QList<Status> &all, Effect e)
{
    for (const Status &s : all)
        if (s.effect == e)
            return s;
    return {e, State::Off, QStringLiteral("missing")};
}

// Two seconds of 320x240 video with a stereo tone
bool makeClip(const QString &path)
{
    QProcess p;
    p.start(QStringLiteral("ffmpeg"),
            {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
             QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc=size=320x240:rate=24:duration=2"),
             QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
             QStringLiteral("sine=frequency=440:duration=2"), QStringLiteral("-ac"), QStringLiteral("2"),
             QStringLiteral("-pix_fmt"), QStringLiteral("yuv420p"), path});
    return p.waitForFinished(30000) && p.exitCode() == 0;
}

} // namespace

class TstEffects : public QObject
{
    Q_OBJECT

private slots:
    void nothingAskedIsOff()
    {
        const QList<Status> all = evaluate({}, playing());
        QCOMPARE(all.size(), 4);
        for (const Status &s : all)
            QCOMPARE(s.state, State::Off);
        QCOMPARE(all.at(0).effect, Effect::Interpolation);
        QCOMPARE(all.at(3).effect, Effect::AudioFx);
    }

    void interpolationOnlyWhenTheFilterIsInVf()
    {
        Wanted w;
        w.interpolation = true;
        w.multiplier = 2;
        w.interpolationModel = QStringLiteral("RIFE 4.6");
        Readback r = playing();
        QCOMPARE(of(evaluate(w, r), Effect::Interpolation), (Status{Effect::Interpolation, State::Blocked, QStringLiteral("滤镜未加载")}));
        r.vf = QByteArray("scale=w=1280,") + interp::kLabel + ":vapoursynth=file=x.vpy";
        r.vfFps = 47.95;
        QCOMPARE(of(evaluate(w, r), Effect::Interpolation), (Status{Effect::Interpolation, State::On, QStringLiteral("×2 RIFE 4.6 · 48 fps")}));
    }

    void interpolationSaysWhyNot()
    {
        Wanted w;
        w.interpolation = true;
        w.interpolationBuilt = false;
        QCOMPARE(of(evaluate(w, playing()), Effect::Interpolation).text, QStringLiteral("此版本不含补帧"));
        w.interpolationBuilt = true;
        w.interpolationNote = QStringLiteral("显卡跟不上");
        const Status s = of(evaluate(w, playing()), Effect::Interpolation);
        QCOMPARE(s.state, State::Blocked);
        QCOMPARE(s.text, QStringLiteral("显卡跟不上"));
        w.multiplier = 2;
        QCOMPARE(of(evaluate(w, {}), Effect::Interpolation).text, QStringLiteral("等待视频"));
    }

    void enhanceNeedsOurShadersLoaded()
    {
        Wanted w;
        w.enhance = true;
        w.shaderDir = QStringLiteral("/opt/mm/shaders");
        w.enhanceInfo = QStringLiteral("片源已够清晰, 不放大");
        Readback r = playing();
        r.glslShaders = "~~/shaders/mine.glsl"; // the user's own, from mpv.conf
        QCOMPARE(of(evaluate(w, r), Effect::Enhance), (Status{Effect::Enhance, State::Blocked, QStringLiteral("片源已够清晰, 不放大")}));
        w.enhanceInfo = QStringLiteral("Anime4K 2x");
        r.glslShaders += ",/opt/mm/shaders/Anime4K_Upscale.glsl";
        QCOMPARE(of(evaluate(w, r), Effect::Enhance), (Status{Effect::Enhance, State::On, QStringLiteral("Anime4K 2x")}));
    }

    void hwdecFallsBackToSoftware()
    {
        Wanted w;
        w.hwdec = QStringLiteral("no");
        QCOMPARE(of(evaluate(w, playing()), Effect::Hwdec).state, State::Off);
        w.hwdec = QStringLiteral("auto-safe");
        Readback r = playing();
        r.hwdecCurrent = QStringLiteral("no");
        const Status soft = of(evaluate(w, r), Effect::Hwdec);
        QCOMPARE(soft.state, State::Blocked);
        QVERIFY(soft.text.contains(QStringLiteral("软解")));
        r.hwdecCurrent = QStringLiteral("vaapi");
        QCOMPARE(of(evaluate(w, r), Effect::Hwdec), (Status{Effect::Hwdec, State::On, QStringLiteral("vaapi")}));
    }

    void audioFxNeedsATrackAndItsFilter()
    {
        Wanted w;
        w.audioFx = true;
        w.audioFxInfo = QStringLiteral("人声增强, 响度拉平");
        Readback r = playing();
        r.audioTracks = 0;
        r.audioPlaying = false;
        QCOMPARE(of(evaluate(w, r), Effect::AudioFx).text, QStringLiteral("没有音轨"));
        r.audioTracks = 2; // tracks there, none playing: turned off, or no audio device opened
        QCOMPARE(of(evaluate(w, r), Effect::AudioFx).text, QStringLiteral("音轨关闭或没有音频设备"));
        r.audioPlaying = true;
        QCOMPARE(of(evaluate(w, r), Effect::AudioFx).state, State::Blocked);
        r.af = QByteArray(audiofx::kLabel) + ":lavfi=graph=%3%anull";
        QCOMPARE(of(evaluate(w, r), Effect::AudioFx), (Status{Effect::AudioFx, State::On, QStringLiteral("人声增强, 响度拉平")}));
    }

    // A real player: the status follows mpv's own af / glsl-shaders / hwdec-current as presets come and go
    void playerReportsWhatMpvRuns()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("no ffmpeg");
        QTemporaryDir dir;
        const QString clip = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(makeClip(clip));
        MpvCore core({.headless = true, .hwdec = QStringLiteral("no")});
        QVERIFY(core.isValid());
        QSignalSpy loaded(&core, &MpvCore::fileLoaded);
        core.load(clip);
        QVERIFY(loaded.wait(10000));
        QTRY_VERIFY_WITH_TIMEOUT(!core.videoSize().isEmpty(), 5000);
        for (const Status &s : core.effects())
            QCOMPARE(s.state, State::Off);

        core.setAudioFx(audiofx::Preset::Live);
        QTRY_COMPARE_WITH_TIMEOUT(of(core.effects(), Effect::AudioFx).state, State::On, 5000);
        core.setAudioFx(audiofx::Preset::Off);
        QTRY_COMPARE_WITH_TIMEOUT(of(core.effects(), Effect::AudioFx).state, State::Off, 5000);

        // 320x240 on a 1080p screen: Anime4K upscales, its shaders show up in glsl-shaders
        core.setEnhanceScreen(QSize(1920, 1080), 60);
        core.setEnhance(enhance::Preset::Anime);
        QTRY_COMPARE_WITH_TIMEOUT(of(core.effects(), Effect::Enhance).state, State::On, 5000);
        // a screen no bigger than the source: nothing to upscale, said so
        core.setEnhanceScreen(QSize(320, 240), 60);
        QTRY_COMPARE_WITH_TIMEOUT(of(core.effects(), Effect::Enhance).state, State::Blocked, 5000);
        QVERIFY(!of(core.effects(), Effect::Enhance).text.isEmpty());

        // software decoding asked for: hwdec reads off; asked for on a machine without one: blocked with a reason
        QCOMPARE(of(core.effects(), Effect::Hwdec).state, State::Off);
        core.setHwdec(QStringLiteral("auto-safe"));
        QTRY_VERIFY_WITH_TIMEOUT(of(core.effects(), Effect::Hwdec).state != State::Off, 5000);
    }
};

QTEST_GUILESS_MAIN(TstEffects)
#include "tst_effects.moc"
