// 画质增强 presets: which shaders a source gets on a screen, Off, and a live player switching presets
#include "MpvCore.h"
#include "VideoEnhance.h"

#include <QFileInfo>
#include <QtTest>
#include <mpv/client.h>

using namespace miru;
using namespace miru::enhance;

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
        QVERIFY(options(Preset::Off, {{1280, 720}, k4k, QStringLiteral("/s")}).isEmpty());
        QCOMPARE(describe(Preset::Off, {}), QStringLiteral("原画"));
    }
    void animeModeFollowsTheSource()
    {
        const QStringList sharp = shaderNames(options(Preset::Anime, {{1920, 1080}, k4k, QStringLiteral("/s")}));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Restore_CNN_M.glsl")));
        QVERIFY(sharp.contains(QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")));
        const QStringList soft = shaderNames(options(Preset::Anime, {{1280, 720}, k4k, QStringLiteral("/s")}));
        QVERIFY(soft.contains(QStringLiteral("Anime4K_Restore_CNN_Soft_M.glsl")));
        QVERIFY(!soft.contains(QStringLiteral("Anime4K_Restore_CNN_M.glsl")));
    }
    void nativeSourcesAreNotUpscaled()
    {
        const Target t{{3840, 2160}, k4k, QStringLiteral("/s")};
        QVERIFY(shaderNames(options(Preset::Anime, t)).isEmpty());
        QVERIFY(shaderNames(options(Preset::Live, t)).isEmpty());
        // a 1080p source on a 1080p screen likewise
        QVERIFY(shaderNames(options(Preset::Anime, {{1920, 1080}, {1920, 1080}, {}})).isEmpty());
    }
    void liveUsesFsrcnnxAndDeband()
    {
        const Options o = options(Preset::Live, {{1920, 1080}, k4k, QStringLiteral("/s")});
        QCOMPARE(shaderNames(o), QStringList{QStringLiteral("FSRCNNX_x2_8-0-4-1.glsl")});
        QCOMPARE(value(o, "deband"), QByteArray("yes"));
    }
    void everyBundledShaderExists()
    {
        const QString dir = bundledShaderDir();
        for (Preset p : {Preset::Anime, Preset::Live})
            for (const QSize src : {QSize(1920, 1080), QSize(1280, 720)})
                for (const QString &s : QString::fromUtf8(value(options(p, {src, k4k, dir}), "glsl-shaders")).split(u':'))
                    QVERIFY2(QFileInfo::exists(s), qPrintable(s));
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
};

QTEST_GUILESS_MAIN(TstEnhance)
#include "tst_enhance.moc"
