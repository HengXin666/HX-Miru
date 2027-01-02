// 画质增强 presets: which shaders a source gets on a screen, Off, the 高 level, a live player switching presets, and
// 补帧: its ladder of multipliers, the vf entry it sets, and the governor that steps it down
#include "MpvCore.h"
#include "Interpolation.h"
#include "VideoEnhance.h"

#include <QDir>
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

// mpv's RPN size expressions (user_shaders.c eval_szexpr) over the given texture sizes
double evalRpn(const QByteArray &expr, const QHash<QByteArray, double> &vars)
{
    QList<double> st;
    for (const QByteArray &t : expr.trimmed().split(' ')) {
        if (t.isEmpty())
            continue;
        if (t.size() == 1 && QByteArray("+-*/<>").contains(t)) {
            const double b = st.takeLast(), a = st.takeLast();
            switch (t[0]) {
            case '+': st << a + b; break;
            case '-': st << a - b; break;
            case '*': st << a * b; break;
            case '/': st << a / b; break;
            case '<': st << double(a < b); break;
            case '>': st << double(a > b); break;
            }
        } else if (vars.contains(t)) {
            st << vars.value(t);
        } else {
            st << t.toDouble();
        }
    }
    return st.size() == 1 ? st.first() : qQNaN();
}

QByteArray lineOf(const QByteArray &glsl, const char *head)
{
    for (const QByteArray &l : glsl.split('\n'))
        if (l.startsWith(head))
            return l.mid(qstrlen(head)).trimmed();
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
        // Anime4K waits for 1.2x; the live chain runs at any upscale, and not at 1:1
        t.viewScale = 1.1;
        QVERIFY(shaderNames(options(Preset::Anime, Level::Standard, t)).isEmpty());
        QVERIFY(shaderNames(options(Preset::Live, Level::Standard, t)).contains(QStringLiteral("ArtCNN_C4F16_DS.glsl")));
        t.viewScale = 1;
        QVERIFY(shaderNames(options(Preset::Live, Level::Standard, t)).isEmpty());
        QVERIFY(describe(Preset::Live, Level::Standard, t).startsWith(QStringLiteral("没有放大")));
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
    void followViewFitsMpvsExpressionLimit()
    {
        // every bundled shader, rewritten: no size or WHEN expression over mpv 0.40's 32 terms (mpv drops the whole
        // shader with "Error while parsing WHEN!"), anamorphic too
        const QDir dir(bundledShaderDir());
        const QStringList files = dir.entryList({QStringLiteral("*.glsl")});
        QVERIFY(files.contains(QStringLiteral("Anime4K_AutoDownscalePre_x2.glsl")));
        for (const QString &f : files) {
            QFile in(dir.filePath(f));
            QVERIFY(in.open(QIODevice::ReadOnly));
            const QByteArray stock = in.readAll();
            for (const double aspect : {1.0, 4.0 / 3, 0.75})
                for (const QByteArray &l : followView(stock, aspect).split('\n'))
                    if (l.startsWith("//!WHEN ") || l.startsWith("//!WIDTH ") || l.startsWith("//!HEIGHT "))
                        QVERIFY2(expressionSize(l) <= kMaxExpression, qPrintable(f + QStringLiteral(": ") + l));
        }
    }
    void followViewKeepsAutoDownscaleDecisions()
    {
        // the stock test on the visible part (NATIVE.w in it standing for the visible width in NATIVE's pixels)
        // against the rewritten one, over zooms and both pixel aspects
        for (const char *name : {"Anime4K_AutoDownscalePre_x2.glsl", "Anime4K_AutoDownscalePre_x4.glsl"}) {
            QFile in(QDir(bundledShaderDir()).filePath(QString::fromLatin1(name)));
            QVERIFY(in.open(QIODevice::ReadOnly));
            const QByteArray stock = in.readAll();
            const QByteArray stockWhen = lineOf(stock, "//!WHEN ");
            QVERIFY(!stockWhen.isEmpty());
            for (const double aspect : {1.0, 4.0 / 3}) {
                const QByteArray when = lineOf(followView(stock, aspect), "//!WHEN ");
                QVERIFY(!when.contains("NATIVE.w NATIVE.w")); // rewritten, not stacked
                QVERIFY(expressionSize("//!WHEN " + when) <= kMaxExpression);
                // 1920x1080 storage (crop 960x540 baked), chain doubled once (MAIN = 2x NATIVE)
                const double nativeW = 960, nativeH = 540, mainW = 1920, mainH = 1080;
                for (double visible = 100; visible <= 960; visible += 7) {
                    const double visW = visible, visH = visible * 9 / 16;
                    for (double zoom = 0.8; zoom < 5; zoom += 0.05) {
                        const double outW = visW * zoom * aspect, outH = visH * zoom;
                        const QHash<QByteArray, double> real = {{"OUTPUT.w", outW}, {"OUTPUT.h", outH},
                                                                 {"NATIVE.w", visW}, {"NATIVE.h", visH}};
                        const QHash<QByteArray, double> mpv = {{"OUTPUT.w", outW},
                                                                {"OUTPUT.h", outH},
                                                                {"NATIVE.w", nativeW},
                                                                {"NATIVE.h", nativeH},
                                                                {"MAIN.w", mainW},
                                                                {"MAIN.h", mainH},
                                                                {"NATIVE_CROPPED.w", visW * mainW / nativeW},
                                                                {"NATIVE_CROPPED.h", visH * mainH / nativeH}};
                        const double want = evalRpn(stockWhen, real), got = evalRpn(when, mpv);
                        // a hair from a threshold rounding may go either way
                        const double sw = outW / visW, sh = outH / visH;
                        const bool edge = std::abs(sw - 2) < 1e-6 || std::abs(sh - 2) < 1e-6 ||
                                          std::abs(sw - 1.2) < 1e-6 || std::abs(sh - 1.2) < 1e-6 ||
                                          std::abs(sw - 4) < 1e-6 || std::abs(sh - 4) < 1e-6 ||
                                          std::abs(sw - 2.4) < 1e-6 || std::abs(sh - 2.4) < 1e-6;
                        if (!edge)
                            QVERIFY2(want == got, qPrintable(QStringLiteral("%1 aspect %2 visible %3 zoom %4")
                                                                 .arg(QString::fromLatin1(name)).arg(aspect)
                                                                 .arg(visible).arg(zoom)));
                    }
                }
            }
        }
        // anything else is substituted term by term
        QCOMPARE(lineOf(followView("//!WHEN OUTPUT.w MAIN.w / 1.200 > OUTPUT.h MAIN.h / 1.200 > *\r\n"), "//!WHEN "),
                 QByteArray("OUTPUT.w NATIVE_CROPPED.w / 1.200 > OUTPUT.h NATIVE_CROPPED.h / 1.200 > *"));
        QCOMPARE(lineOf(followView("//!WIDTH OUTPUT.w 2 /\n"), "//!WIDTH "),
                 QByteArray("MAIN.w OUTPUT.w * NATIVE_CROPPED.w / 2 /"));
        // a plane test (KrigBilateral) is not about the view and stays
        QCOMPARE(lineOf(followView("//!WHEN CHROMA.w LUMA.w <\n"), "//!WHEN "), QByteArray("CHROMA.w LUMA.w <"));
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
    void liveUsesArtcnnKrigAndDeband()
    {
        const Options o = options(Preset::Live, Level::Standard, {{1920, 1080}, k4k, QStringLiteral("/s")});
        const QStringList chain{QStringLiteral("ArtCNN_C4F16_DS.glsl"), QStringLiteral("KrigBilateral.glsl")};
        QCOMPARE(shaderNames(o), chain);
        QCOMPARE(value(o, "deband"), QByteArray("yes"));
        // the bundled ArtCNN, rewritten to follow the view, doubles as soon as the visible part is scaled up at all
        QFile in(QDir(bundledShaderDir()).filePath(QStringLiteral("ArtCNN_C4F16_DS.glsl")));
        QVERIFY(in.open(QIODevice::ReadOnly));
        const QByteArray when = lineOf(followView(in.readAll()), "//!WHEN ");
        const auto runs = [&](double scale) {
            return evalRpn(when, {{"OUTPUT.w", 1920 * scale}, {"OUTPUT.h", 1080 * scale},
                                  {"NATIVE_CROPPED.w", 1920}, {"NATIVE_CROPPED.h", 1080}});
        };
        QCOMPARE(runs(1.0), 0.0);
        QCOMPARE(runs(1.05), 1.0);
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
        // the live chain has one level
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
    // The governor's readings come back as async replies in any order; a round is a sample only once all are in,
    // and a round cancelled by a new rung or mode gives none
    void interpolationPollCollectsReplies()
    {
        using interp::Poll;
        Poll poll;
        QVERIFY(!poll.busy());
        QVERIFY(!poll.reply(Poll::Drops, 5)); // no round asked for
        poll.begin(7.5);
        QVERIFY(poll.busy());
        const std::pair<Poll::Field, double> replies[] = {{Poll::VfFps, 47.95}, {Poll::Avsync, -0.05},
                                                          {Poll::Seeking, 0},   {Poll::DecoderDrops, 2},
                                                          {Poll::Drops, 3}};
        for (const auto &[field, value] : replies)
            QVERIFY(!poll.reply(field, value));
        QVERIFY(poll.reply(Poll::PausedForCache, std::nullopt)); // an unreadable flag reads false
        QVERIFY(!poll.busy());
        const interp::Sample s = poll.sample(true, false, false);
        QCOMPARE(s.time, 7.5);
        QCOMPARE(s.drops, qint64(5));
        QCOMPARE(s.avsync, -0.05);
        QVERIFY(s.playing);
        QCOMPARE(poll.vfFps(), 47.95);
        QVERIFY(!poll.sample(true, true, false).playing);
        QVERIFY(!poll.sample(false, false, false).playing);
        QVERIFY(!poll.sample(true, false, true).playing);

        poll.begin(8.5);
        QVERIFY(!poll.reply(Poll::Seeking, 1));
        for (int f = 0; f < Poll::kFields; ++f)
            if (f != Poll::Seeking)
                poll.reply(f, 0);
        QVERIFY(!poll.sample(true, false, false).playing); // seeking

        poll.begin(9.5);
        poll.cancel();
        for (int f = 0; f < Poll::kFields; ++f)
            QVERIFY(!poll.reply(f, 1));
        QVERIFY(!poll.busy());
        poll.begin(10.5); // the next round counts again
        for (int f = 0; f + 1 < Poll::kFields; ++f)
            QVERIFY(!poll.reply(f, 0));
        QVERIFY(poll.reply(Poll::kFields - 1, 0));
        QVERIFY(!poll.reply(Poll::kFields, 0)); // not a field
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
        core.setEnhance(Preset::Live); // set without waiting for mpv: the value lands shortly after
        QTRY_COMPARE_WITH_TIMEOUT(prop(h, "deband"), QByteArray("yes"), 2000);
        core.setEnhance(Preset::Off);
        QTRY_COMPARE_WITH_TIMEOUT(prop(h, "deband"), QByteArray("no"), 2000);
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
