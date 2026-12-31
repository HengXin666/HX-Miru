// 画质增强 presets: which shaders a source gets on a screen, Off, the 高 level, a live player switching presets, and
// 补帧: its ladder of multipliers, the vf entry it sets, and the governor that steps it down
#include "MpvCore.h"
#include "Interpolation.h"
#include "VideoEnhance.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>
#include <mpv/client.h>

using namespace mitemite;
using namespace mitemite::enhance;

namespace {

const QSize k4k{3840, 2160};

QByteArray value(const Options &o, const char *key)
{
    for (const auto &[k, v] : o)
        if (k == key)
            return v;
    return {};
}

QStringList shaderNames(const Options &o)
{
    QStringList out;
    for (const QString &p : QString::fromUtf8(value(o, "glsl-shaders")).split(u':', Qt::SkipEmptyParts))
        out << QFileInfo(p).fileName();
    return out;
}

QByteArray prop(mpv_handle *h, const char *name)
{
    char *v = mpv_get_property_string(h, name);
    const QByteArray out(v ? v : "");
    mpv_free(v);
    return out;
}

} // namespace

class TstEnhance : public QObject
{
    Q_OBJECT

private slots:
    void namesRoundTrip()
    {
        for (Preset p : {Preset::Off, Preset::Anime, Preset::Live})
            QCOMPARE(parse(name(p)), p);
        QVERIFY(!parse(QStringLiteral("ultra")));
    }
    void offSetsNothing()
    {
        QVERIFY(options(Preset::Off, Level::Standard, {{1280, 720}, k4k, QStringLiteral("/s")}).isEmpty());
        QCOMPARE(describe(Preset::Off, Level::Standard, {}), QStringLiteral("原画"));
    }
    void animeModeFollowsTheSource()
    {
        const QStringList sharp = shaderNames(options(Preset::Anime, Level::Standard, {{1920, 1080}, k4k, QStringLiteral("/s")}));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Restore_CNN_M.glsl")));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")));
        const QStringList soft = shaderNames(options(Preset::Anime, Level::Standard, {{1280, 720}, k4k, QStringLiteral("/s")}));
        QVERIFY(soft.contains(QStringLiteral("Anime4K_Restore_CNN_Soft_M.glsl")));
        QVERIFY(!soft.contains(QStringLiteral("Anime4K_Restore_CNN_M.glsl")));
    }
    void nativeSourcesAreNotUpscaled()
    {
        const Target t{{3840, 2160}, k4k, QStringLiteral("/s")};
        QVERIFY(shaderNames(options(Preset::Anime, Level::Standard, t)).isEmpty());
        QVERIFY(shaderNames(options(Preset::Live, Level::Standard, t)).isEmpty());
        // a 1080p source on a 1080p screen likewise
        QVERIFY(shaderNames(options(Preset::Anime, Level::Standard, {{1920, 1080}, {1920, 1080}, {}})).isEmpty());
    }
    // the screen alone decides at zoom 0; zoomed in, the view's own scale counts
    void zoomCountsAsScalingUp()
    {
        Target t{{1920, 1080}, {1920, 1080}, QStringLiteral("/s")};
        QVERIFY(shaderNames(options(Preset::Anime, Level::Standard, t)).isEmpty());
        QVERIFY(describe(Preset::Anime, Level::Standard, t).contains(QStringLiteral("Ctrl+=")));
        QVERIFY(describe(Preset::Anime, Level::Standard, t).contains(QStringLiteral("1920×1080")));
        t.viewScale = 1.25 * 1.25;
        QVERIFY(shaderNames(options(Preset::Anime, Level::Standard, t)).contains(QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")));
        QCOMPARE(describe(Preset::Anime, Level::Standard, t), QStringLiteral("Anime4K A"));
        t.cropped = true;
        QCOMPARE(describe(Preset::Anime, Level::Standard, t), QStringLiteral("Anime4K A · 只算可见区域"));
        t.viewScale = 1.1;
        QVERIFY(shaderNames(options(Preset::Live, Level::Standard, t)).isEmpty());
        QCOMPARE(upscale({{1920, 1080}, k4k, {}, 0, 0, 1.5}), 2.0); // fullscreen is still the larger
    }
    void cropShaderKeepsTheRectangleAtNative()
    {
        const Shader s = cropShader(QRect(360, 202, 1200, 676));
        QCOMPARE(s.fileName, QStringLiteral("crop-360-202-1200x676.glsl"));
        QVERIFY(s.text.contains("//!HOOK NATIVE"));
        QVERIFY(s.text.contains("//!WIDTH 1200\n//!HEIGHT 676\n"));
        QVERIFY(!s.text.contains("OFFSET")); // mpv would move its scaler's source rectangle by it
        QVERIFY(s.text.contains("vec2(1200.0, 676.0) + vec2(360.0, 202.0)"));
        QVERIFY(cropShader(QRect(0, 0, 2, 2)).fileName != s.fileName); // mpv caches by path
    }
    void comparisonShadersHookThePresetsPlane()
    {
        QVERIFY(saveOriginal(Preset::Anime).text.contains("//!HOOK MAIN\n"));
        QVERIFY(saveOriginal(Preset::Live).text.contains("//!HOOK LUMA\n"));
        QVERIFY(saveOriginal(Preset::Anime).text.contains("//!SAVE MITEMITE_ORIG"));
        const Shader left = mixShader(Preset::Anime, 0.5, true);
        QVERIFY(left.text.contains("//!BIND MITEMITE_ORIG"));
        QVERIFY(left.text.contains("HOOKED_pos.x < 0.500000"));
        QVERIFY(left.text.contains("left == true"));
        QVERIFY(mixShader(Preset::Anime, 0.5, false).text.contains("left == false"));
        QVERIFY(mixShader(Preset::Anime, 0.5, false).fileName != left.fileName);
        // a drag reuses programs: nearby positions share a step, and the line stays in the plane
        QCOMPARE(mixShader(Preset::Anime, 0.5001, true).fileName, left.fileName);
        QCOMPARE(quantizeSplit(1.7), 1.0);
        QCOMPARE(quantizeSplit(-1), 0.0);
        QCOMPARE(quantizeSplit(0.25), 0.25);
    }
    void liveUsesFsrcnnxAndDeband()
    {
        const Options o = options(Preset::Live, Level::Standard, {{1920, 1080}, k4k, QStringLiteral("/s")});
        QCOMPARE(shaderNames(o), QStringList{QStringLiteral("FSRCNNX_x2_8-0-4-1.glsl")});
        QCOMPARE(value(o, "deband"), QByteArray("yes"));
    }
    void everyBundledShaderExists()
    {
        const QString dir = bundledShaderDir();
        for (Preset p : {Preset::Anime, Preset::Live})
            for (Level l : {Level::Standard, Level::High})
                for (const QSize src : {QSize(1920, 1080), QSize(1280, 720)})
                    for (const QString &s : QString::fromUtf8(value(options(p, l, {src, k4k, dir}), "glsl-shaders")).split(u':'))
                        QVERIFY2(QFileInfo::exists(s), qPrintable(s));
    }
    void highLevelUsesAnime4kVl()
    {
        for (Level l : {Level::Standard, Level::High})
            QCOMPARE(parseLevel(name(l)), l);
        const QStringList sharp = shaderNames(options(Preset::Anime, Level::High, {{1920, 1080}, k4k, QStringLiteral("/s")}));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Restore_CNN_VL.glsl")));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Upscale_CNN_x2_VL.glsl")));
        QVERIFY(!sharp.contains(QStringLiteral("Anime4K_Restore_CNN_M.glsl")));
        const QStringList soft = shaderNames(options(Preset::Anime, Level::High, {{1280, 720}, k4k, QStringLiteral("/s")}));
        QVERIFY(soft.contains(QStringLiteral("Anime4K_Restore_CNN_Soft_VL.glsl")));
        // FSRCNNX has one level
        const Target live{{1920, 1080}, k4k, QStringLiteral("/s")};
        QCOMPARE(options(Preset::Live, Level::High, live), options(Preset::Live, Level::Standard, live));
    }
    void interpolationLadder()
    {
        using interp::Mode;
        for (Mode m : {Mode::Off, Mode::Double, Mode::Display})
            QCOMPARE(interp::parse(interp::name(m)), m);
        QVERIFY(interp::ladder(Mode::Off, 24, 144).isEmpty());
        QCOMPARE(interp::ladder(Mode::Double, 24, 144), QList<int>({2}));
        QCOMPARE(interp::ladder(Mode::Display, 24000.0 / 1001, 144), QList<int>({6, 3, 2}));
        QCOMPARE(interp::ladder(Mode::Display, 24, 240), QList<int>({8, 4, 2})); // capped at kMaxMultiplier
        QCOMPARE(interp::ladder(Mode::Display, 30000.0 / 1001, 59.94), QList<int>({2}));
        QCOMPARE(interp::ladder(Mode::Display, 60, 60), QList<int>({2})); // never below 2x once asked for
        QCOMPARE(interp::ladder(Mode::Display, 0, 144), QList<int>({2}));  // frame rate not known yet
    }
    // The rungs the bench machine kept up with (docs/rife-bench.md): 4.6 runs 2x at 1080p and 3x at 720p, nothing
    // at 1440p or 4K; 4.25 lite does not keep up with 2x at 1080p, so a live-action 1080p video runs 4.6
    void interpolationTiersFollowTheBench()
    {
        using interp::Mode;
        using interp::Model;
        const double fps = 24000.0 / 1001;
        const QSize hd{1280, 720}, fhd{1920, 1080}, qhd{2560, 1440}, uhd{3840, 2160};
        QCOMPARE(interp::ladder(Mode::Display, fps, 159.98, fhd, Model::Anime), QList<int>({2}));
        QCOMPARE(interp::ladder(Mode::Display, fps, 159.98, hd, Model::Anime), QList<int>({3, 2}));
        QCOMPARE(interp::ladder(Mode::Display, fps, 240, hd, Model::Anime), QList<int>({2}));
        QCOMPARE(interp::ladder(Mode::Double, fps, 60, fhd, Model::Anime), QList<int>({2}));
        QVERIFY(interp::ladder(Mode::Double, fps, 60, qhd, Model::Anime).isEmpty());
        QVERIFY(interp::ladder(Mode::Display, fps, 159.98, uhd, Model::Anime).isEmpty());
        QVERIFY(interp::ladder(Mode::Double, fps, 60, fhd, Model::General).isEmpty());
        QCOMPARE(interp::pick(Model::General, fhd, fps), Model::Anime);
        QCOMPARE(interp::pick(Model::General, hd, fps), Model::General);
        QCOMPARE(interp::pick(Model::General, uhd, fps), Model::General); // 4.6 does not fit either: no swap
        QCOMPARE(interp::pick(Model::Anime, uhd, fps), Model::Anime);
        QCOMPARE(interp::pick(Model::General, {}, 0), Model::General); // size not known yet
    }
    void interpolationFilterCarriesItsParameters()
    {
        const interp::Bundle b{QStringLiteral("/a b/vs/interpolate.vpy"), QStringLiteral("/a b/lib/librife.so"),
                               QStringLiteral("/a b/models")};
        const QByteArray vf = interp::filter(b, interp::Model::Anime, 3, {3840, 2160});
        QVERIFY(vf.startsWith("@mitemite-rife:vapoursynth=file=%23%/a b/vs/interpolate.vpy:"));
        const qsizetype at = vf.indexOf(":user-data=%");
        QVERIFY(at > 0);
        const QByteArray rest = vf.mid(at + 12);
        const int len = rest.left(rest.indexOf('%')).toInt();
        const QByteArray json = rest.mid(rest.indexOf('%') + 1);
        QCOMPARE(json.size(), len); // the quoting length covers exactly the JSON
        const QJsonObject o = QJsonDocument::fromJson(json).object();
        QCOMPARE(o.value(QStringLiteral("factor")).toInt(), 3);
        QCOMPARE(o.value(QStringLiteral("model")).toString(), QStringLiteral("/a b/models/rife-v4.6_ensembleFalse"));
        QCOMPARE(o.value(QStringLiteral("plugin")).toString(), b.plugin);
        QVERIFY(o.value(QStringLiteral("uhd")).toBool());
        const QByteArray live = interp::filter(b, interp::Model::General, 2, {1920, 1080});
        QVERIFY(live.contains("rife-v4.25-lite_ensembleFalse"));
        QVERIFY(live.contains("\"uhd\":false"));
        QVERIFY(vf.contains(":concurrent-frames=4:")); // a few frames in flight, not one per core
    }
    void governorStepsDownOnlyOnSustainedDrops()
    {
        interp::Governor g;
        const double fps = 48;
        qint64 drops = 0;
        double t = 0;
        const auto tick = [&](qint64 dropped, bool playing = true, double avsync = 0) {
            t += 1;
            drops += dropped;
            return g.overloaded({t, drops, avsync, playing}, fps);
        };
        // keeping up for a minute, with the odd dropped frame
        for (int i = 0; i < 60; ++i)
            QVERIFY(!tick(i % 10 == 0 ? 1 : 0));
        // a burst during the warm-up after a pause does not count
        QVERIFY(!tick(0, false));
        for (int i = 0; i < 3; ++i)
            QVERIFY(!tick(40));
        // then a fifth of the frames dropped: the first bad window warns, the second steps down
        int steps = 0;
        bool down = false;
        while (!down && steps < 10) {
            down = tick(10);
            ++steps;
        }
        QVERIFY(down);
        QCOMPARE(steps, 4); // two 2-second windows
        // the next rung warms up again before it is judged
        for (int i = 0; i < 3; ++i)
            QVERIFY(!tick(10));
        // audio running away from video counts as well
        interp::Governor h;
        t = 0;
        bool drift = false;
        for (int i = 0; i < 10 && !drift; ++i) {
            t += 1;
            drift = h.overloaded({t, 0, 0.5, true}, fps);
        }
        QVERIFY(drift);
    }
    // A real player: a preset sets its options, Off puts back what was there before (mpv.conf values included)
    void playerSwitchesAndRestores()
    {
        MpvCore core({.headless = true});
        QVERIFY(core.isValid());
        mpv_handle *h = core.handle().get();
        mpv_set_property_string(h, "deband", "no");
        core.setEnhanceScreen(k4k);
        core.setEnhance(Preset::Live);
        QCOMPARE(prop(h, "deband"), QByteArray("yes"));
        core.setEnhance(Preset::Off);
        QCOMPARE(prop(h, "deband"), QByteArray("no"));
        QCOMPARE(prop(h, "glsl-shaders"), QByteArray(""));
        QCOMPARE(core.enhanceInfo(), QStringLiteral("原画"));
    }
    // Without a VapourSynth libmpv and the bundled RIFE (the native test build), 补帧 is off and touches no filter
    void interpolationNeedsTheBundle()
    {
        if (interp::bundled())
            QSKIP("this build bundles RIFE");
        MpvCore core({.headless = true});
        mpv_handle *h = core.handle().get();
        mpv_set_property_string(h, "vf", "lavfi=[hflip]");
        core.setInterpolation(interp::Mode::Double);
        QVERIFY(!core.interpolationAvailable());
        QCOMPARE(core.interpolationMultiplier(), 0);
        QVERIFY(prop(h, "vf").contains("hflip"));
        QVERIFY(!prop(h, "vf").contains("vapoursynth"));
    }
};

QTEST_GUILESS_MAIN(TstEnhance)
#include "tst_enhance.moc"
