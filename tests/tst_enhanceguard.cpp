// 画质增强 never takes the player down: every bundled chain fits vo_gpu's planes, a pass that would abort it is
// caught before mpv sees it, and a run that died on a chain leaves the next one on the original
#include "EnhanceGuard.h"
#include "VideoEnhance.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <unistd.h>

using namespace mitemite::enhance;

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void writeFile(const QString &path, const QByteArray &text)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(text);
}

QByteArray pass(const char *hook, const char *save, int components)
{
    QByteArray s = "//!DESC test pass\n//!HOOK " + QByteArray(hook) + "\n//!BIND HOOKED\n";
    if (*save)
        s += "//!SAVE " + QByteArray(save) + '\n';
    if (components)
        s += "//!COMPONENTS " + QByteArray::number(components) + '\n';
    return s + "vec4 hook()\n{\n    return HOOKED_tex(HOOKED_pos);\n}\n";
}

} // namespace

class TstEnhanceGuard : public QObject
{
    Q_OBJECT

private slots:
    // r47 aborted in video.c copy_image: ArtCNN's last pass wrote LUMA back with 4 components, 4 + chroma 2 > 4
    void everyBundledShaderFitsThePlanes()
    {
        const QDir dir(bundledShaderDir());
        const QStringList files = dir.entryList({QStringLiteral("*.glsl")}, QDir::Files);
        QVERIFY(files.contains(QStringLiteral("ArtCNN_C4F16_DS.glsl")));
        for (const QString &f : files)
            QVERIFY2(planeOverflow(readAll(dir.filePath(f))).isEmpty(), qPrintable(f));
        // and every chain a preset picks, zoomed far in on a small source
        Target t{{640, 360}, {3840, 2160}, dir.path()};
        t.viewScale = 8;
        for (Preset p : {Preset::Anime, Preset::Live})
            for (Level l : {Level::Standard, Level::High})
                for (const auto &[key, value] : options(p, l, t))
                    if (key == "glsl-shaders")
                        for (const QString &s : QString::fromUtf8(value).split(u':', Qt::SkipEmptyParts))
                            QVERIFY2(planeOverflow(readAll(s)).isEmpty(), qPrintable(s));
    }
    void aPassThatOverflowsAPlaneIsCaught()
    {
        QVERIFY(planeOverflow(pass("LUMA", "", 4)).contains(QStringLiteral("LUMA 4")));
        QVERIFY(planeOverflow(pass("LUMA", "LUMA", 2)).contains(QStringLiteral("LUMA 2")));
        QVERIFY(planeOverflow(pass("CHROMA", "", 3)).contains(QStringLiteral("CHROMA 3")));
        QVERIFY(planeOverflow(pass("RGB", "", 4)).contains(QStringLiteral("test pass")));
        // saved under another name, into MAIN, or within the plane: nothing is packed past 4
        QVERIFY(planeOverflow(pass("LUMA", "conv2d", 4)).isEmpty());
        QVERIFY(planeOverflow(pass("MAIN", "", 4)).isEmpty());
        QVERIFY(planeOverflow(pass("LUMA", "", 1)).isEmpty());
        QVERIFY(planeOverflow(pass("CHROMA", "", 2)).isEmpty());
        QVERIFY(planeOverflow(pass("LUMA", "", 0)).isEmpty());
        // the bad pass after a good one, as in the real file
        QVERIFY(!planeOverflow(pass("LUMA", "conv2d", 4) + pass("LUMA", "", 4)).isEmpty());
        // the upstream ArtCNN header, the pass that crashed r47
        QVERIFY(!planeOverflow("//!DESC ArtCNN C4F16 DS (Depth-To-Space)\n//!COMPUTE 12 16 12 16\n//!HOOK LUMA\n"
                               "//!BIND conv2d_6\n//!WIDTH LUMA.w 2.0 *\n//!HEIGHT LUMA.h 2.0 *\n//!COMPONENTS 4\n"
                               "void hook() {}\n")
                     .isEmpty());
    }
    void aRunThatDiedOnAChainHoldsTheNextOne()
    {
        QTemporaryDir d;
        const QString armed = d.filePath(QStringLiteral("enhance-armed"));
        QVERIFY(!CrashGuard(d.path(), QStringLiteral("r1")).tripped());
        {
            CrashGuard g(d.path(), QStringLiteral("r1"));
            g.arm();
            QVERIFY(QFileInfo::exists(armed));
            g.disarm(); // the chain drew
            QVERIFY(!QFileInfo::exists(armed));
        }
        QVERIFY(!CrashGuard(d.path(), QStringLiteral("r1")).tripped());
        // the process that armed it is gone (no such pid): the next start holds enhancement back
        writeFile(armed, "2147483646");
        QVERIFY(CrashGuard(d.path(), QStringLiteral("r1")).tripped());
        QVERIFY(!QFileInfo::exists(armed));
        QVERIFY(CrashGuard(d.path(), QStringLiteral("r1")).tripped()); // until turned off and on
        QVERIFY(!CrashGuard(d.path(), QStringLiteral("r2")).tripped()); // or a new release
        CrashGuard g(d.path(), QStringLiteral("r1"));
        g.reset();
        QVERIFY(!g.tripped());
        QVERIFY(!CrashGuard(d.path(), QStringLiteral("r1")).tripped());
    }
    void anotherRunningPlayerIsNotACrash()
    {
        QTemporaryDir d;
        writeFile(d.filePath(QStringLiteral("enhance-armed")), QByteArray::number(qint64(getppid())));
        QVERIFY(!CrashGuard(d.path(), QStringLiteral("r1")).tripped());
    }
    // a phone video stored 2336x1080 and turned a quarter is 1080x2336 on screen: smaller than a 2560x1600 screen
    void aQuarterTurnIsMeasuredAsShown()
    {
        Target t{{2336, 1080}, {2560, 1600}, QStringLiteral("/s")};
        QVERIFY(upscale(t) > 1);
        t.quarterTurn = true;
        QVERIFY(upscale(t) < 1);
        QVERIFY(options(Preset::Live, Level::Standard, t).size() == 1); // deband only, no shaders
    }
};

QTEST_GUILESS_MAIN(TstEnhanceGuard)
#include "tst_enhanceguard.moc"
