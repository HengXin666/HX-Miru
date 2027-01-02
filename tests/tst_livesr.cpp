// 真人高档: what counts as installed, the engine cache key, the real-time gate, the vf entry, and the tier building an
// engine in the background before it hands out SPAN, or falling back with a reason
#include "LiveSr.h"
#include "testutil.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <dlfcn.h>

#include <cstdio>

using namespace mitemite::livesr;

namespace {

const QString kGpu = QStringLiteral("NVIDIA GeForce RTX 4080 Laptop GPU");

// A runtime under root/data whose builder is the given shell script and whose "libnvinfer" is libc, so it loads
void fakeRuntime(const QString &root, const QByteArray &builder)
{
    const QString data = root + QStringLiteral("/data");
    QDir().mkpath(data + QStringLiteral("/lib"));
    testutil::touch(data + QStringLiteral("/libvstrt.so"));
    testutil::touch(data + QStringLiteral("/2xLiveActionV1_SPAN_fp16.onnx"));
    testutil::touch(data + QStringLiteral("/VERSION"), "11.5.0\n");
    Dl_info info{};
    dladdr(reinterpret_cast<void *>(&std::printf), &info);
    QFile::link(QString::fromLocal8Bit(info.dli_fname), data + QStringLiteral("/lib/libnvinfer.so.11"));
    const QString b = data + QStringLiteral("/hx-trt-build");
    testutil::touch(b, "#!/bin/sh\n" + builder);
    QFile::setPermissions(b, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString gpu = root + QStringLiteral("/gpus/0000:01:00.0");
    QDir().mkpath(gpu);
    testutil::touch(gpu + QStringLiteral("/information"), "Model: \t\t " + kGpu.toUtf8() + "\nIRQ: 190\n");
}

Paths pathsIn(const QString &root)
{
    return {QStringLiteral("/app/share/hx-mitemite/vs/span.vpy"), root + QStringLiteral("/data"),
            root + QStringLiteral("/cache"), root + QStringLiteral("/gpus")};
}

// asks until the tier hands out an entry or settles on a reason, as MpvCore does on changed()
Pick settle(Tier &tier, QSize source, double fps, QStringList *notes = nullptr)
{
    QSignalSpy spy(&tier, &Tier::changed);
    for (int i = 0; i < 20; ++i) {
        const Pick p = tier.pick(source, fps);
        if (notes && !p.note.isEmpty() && (notes->isEmpty() || notes->last() != p.note))
            *notes << p.note;
        if (!p.vf.isEmpty() || !spy.wait(5000))
            return p;
    }
    return {};
}

} // namespace

class TstLiveSr : public QObject
{
    Q_OBJECT
private slots:
    void installedNeedsEveryFile()
    {
        QTemporaryDir d;
        QVERIFY(!installed(d.path() + QStringLiteral("/data")));
        fakeRuntime(d.path(), "exit 0\n");
        const auto r = installed(d.path() + QStringLiteral("/data"));
        QVERIFY(r);
        QCOMPARE(r->version, QStringLiteral("11.5.0"));
        QVERIFY(r->plugin.endsWith(QStringLiteral("/data/libvstrt.so")));
        QFile::remove(r->model);
        QVERIFY(!installed(d.path() + QStringLiteral("/data")));
    }

    void gpuAndEngineKey()
    {
        QTemporaryDir d;
        QCOMPARE(gpuName(d.path()), QString());
        fakeRuntime(d.path(), "exit 0\n");
        QCOMPARE(gpuName(d.path() + QStringLiteral("/gpus")), kGpu);
        QCOMPARE(engineFile(QStringLiteral("/c"), kGpu, QStringLiteral("11.5.0"), {1280, 720}),
                 QStringLiteral("/c/span_NVIDIA-GeForce-RTX-4080-Laptop-GPU_trt11.5.0_1280x720.engine"));
    }

    // 720p film keeps up, 1080p film and 720p at 补帧 x2 or 60 fps do not (kPixelRate from the 4080 bench)
    void realTimeGate()
    {
        QVERIFY(keepsUp({1280, 720}, 23.976));
        QVERIFY(keepsUp({1280, 720}, 30));
        QVERIFY(!keepsUp({1280, 720}, 60));
        QVERIFY(!keepsUp({1920, 1080}, 23.976));
        QVERIFY(!keepsUp({1280, 720}, 2 * 23.976));
        QVERIFY(keepsUp({854, 480}, 60));
        QVERIFY(!keepsUp({}, 24));
        QVERIFY(!keepsUp({1280, 720}, 0));
    }

    void onlySmallSources()
    {
        QVERIFY(smallEnough({1280, 720}));
        QVERIFY(smallEnough({720, 1280})); // a phone video on its side
        QVERIFY(smallEnough({854, 480}));
        QVERIFY(!smallEnough({1920, 1080}));
        QVERIFY(!smallEnough({1440, 810}));
    }

    void filterEntry()
    {
        const Runtime r{QStringLiteral("/d/libvstrt.so"), {}, {}, {}, {}};
        const QByteArray vf = filter(QStringLiteral("/a b/span.vpy"), r, QStringLiteral("/c/x:y.engine"));
        QVERIFY(vf.startsWith("@mitemite-span:vapoursynth=file=%13%/a b/span.vpy:"));
        const QByteArray data = vf.mid(vf.indexOf(":user-data=%") + 12);
        const QJsonObject o = QJsonDocument::fromJson(data.mid(data.indexOf('%') + 1)).object();
        QCOMPARE(o.value(QStringLiteral("plugin")).toString(), QStringLiteral("/d/libvstrt.so"));
        QCOMPARE(o.value(QStringLiteral("engine")).toString(), QStringLiteral("/c/x:y.engine"));
    }

    void notInstalledOrNoGpu()
    {
        QTemporaryDir d;
        Tier none(pathsIn(d.path()));
        QCOMPARE(none.pick({1280, 720}, 24).note, QStringLiteral("高档运行库未安装"));
        fakeRuntime(d.path(), "exit 0\n");
        Paths p = pathsIn(d.path());
        p.gpuInfo = d.path() + QStringLiteral("/none");
        Tier noGpu(p);
        QCOMPARE(noGpu.pick({1280, 720}, 24).note, QStringLiteral("高档要 NVIDIA 显卡驱动"));
    }

    // the first pick starts the build and says so; once built and TensorRT loaded, SPAN's entry with that engine
    void buildsThenRuns()
    {
        QTemporaryDir d;
        fakeRuntime(d.path(), "echo progress 40\necho engine > \"$2\"\necho progress 100\n");
        Tier tier(pathsIn(d.path()));
        QStringList notes;
        const Pick p = settle(tier, {1280, 720}, 23.976, &notes);
        QVERIFY2(!p.vf.isEmpty(), qPrintable(notes.join(u'|')));
        QVERIFY(notes.first().startsWith(QStringLiteral("首次使用, 正在为 1280x720 构建 TensorRT 引擎")));
        QVERIFY(notes.contains(QStringLiteral("正在加载 TensorRT")));
        const QString engine = engineFile(d.path() + QStringLiteral("/cache"), kGpu, QStringLiteral("11.5.0"), {1280, 720});
        QVERIFY(QFileInfo::exists(engine));
        QVERIFY(!QFileInfo::exists(engine + QStringLiteral(".part")));
        QVERIFY(p.vf.contains(engine.toUtf8()));
        // cached: the next player gets it without a build
        Tier again(pathsIn(d.path()));
        QVERIFY(!settle(again, {1280, 720}, 23.976).vf.isEmpty());
    }

    void failedBuildIsNotRetried()
    {
        QTemporaryDir d;
        fakeRuntime(d.path(), "echo half > \"$2\"\nexit 3\n");
        Tier tier(pathsIn(d.path()));
        QCOMPARE(settle(tier, {1280, 720}, 24).note, QStringLiteral("TensorRT 引擎构建失败"));
        QCOMPARE(tier.pick({1280, 720}, 24).note, QStringLiteral("TensorRT 引擎构建失败"));
        QCOMPARE(QDir(d.path() + QStringLiteral("/cache")).entryList(QDir::Files), QStringList());
    }

    void tooSlowOrRefusedStaysStandard()
    {
        QTemporaryDir d;
        fakeRuntime(d.path(), "echo engine > \"$2\"\n");
        Tier tier(pathsIn(d.path()));
        QCOMPARE(tier.pick({1920, 1080}, 10).note, QStringLiteral("只用于 720p 及以下片源"));
        QVERIFY(tier.pick({1280, 720}, 60).note.startsWith(QStringLiteral("显卡跟不上 1280x720")));
        QVERIFY(!QDir(d.path() + QStringLiteral("/cache")).exists()); // no build for a size that would not run
        QVERIFY(!settle(tier, {1280, 720}, 24).vf.isEmpty());
        tier.failed({1280, 720});
        QCOMPARE(tier.pick({1280, 720}, 24).note, QStringLiteral("高档启动失败"));
    }
};

QTEST_GUILESS_MAIN(TstLiveSr)
#include "tst_livesr.moc"
