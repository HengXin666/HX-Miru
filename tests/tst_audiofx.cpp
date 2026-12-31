// 音效 presets: names, the lavfi graph each preset builds, quoting into mpv's `af`, ffmpeg running every graph on a
// 5.1 track from an awkward SOFA path, and a live player switching presets without reloading
#include "AudioEffect.h"
#include "MpvCore.h"

#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <mpv/client.h>

using namespace mitemite;
using namespace mitemite::audiofx;

namespace {

const Preset kAll[] = {Preset::Off, Preset::Anime, Preset::Live, Preset::Surround};

QByteArray prop(mpv_handle *h, const char *name)
{
    char *v = mpv_get_property_string(h, name);
    const QByteArray out(v ? v : "");
    mpv_free(v);
    return out;
}

bool ffmpeg(const QStringList &args, QByteArray *err = nullptr)
{
    QProcess p;
    p.start(QStringLiteral("ffmpeg"), QStringList{QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y")} + args);
    const bool ok = p.waitForFinished(60000) && p.exitCode() == 0;
    if (err)
        *err = p.readAllStandardError();
    return ok;
}

// Two seconds of 5.1: a different tone in each channel
bool make51(const QString &path)
{
    return ffmpeg({QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
                   QStringLiteral("sine=f=440:d=2,pan=5.1|FL=c0|FR=0.5*c0|FC=c0|LFE=0.3*c0|BL=0.4*c0|BR=0.4*c0"),
                   QStringLiteral("-c:a"), QStringLiteral("pcm_s16le"), path});
}

int channels(const QString &path)
{
    QProcess p;
    p.start(QStringLiteral("ffprobe"), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-show_entries"),
                                        QStringLiteral("stream=channels"), QStringLiteral("-of"), QStringLiteral("csv=p=0"), path});
    return p.waitForFinished(30000) ? p.readAllStandardOutput().trimmed().toInt() : -1;
}

} // namespace

class TstAudioFx : public QObject
{
    Q_OBJECT

private slots:
    void namesRoundTrip()
    {
        for (Preset p : kAll)
            QCOMPARE(parse(name(p)), p);
        QVERIFY(!parse(QStringLiteral("loud")));
    }
    void offLeavesTheUsersChainAlone()
    {
        QVERIFY(graph(Preset::Off, QStringLiteral("/s.sofa")).isEmpty());
        QCOMPARE(afValue("lavfi=[loudnorm]", Preset::Off, {}), QByteArray("lavfi=[loudnorm]"));
        QCOMPARE(afValue({}, Preset::Off, {}), QByteArray());
    }
    void everyPresetEndsInTheLimiter()
    {
        for (Preset p : {Preset::Anime, Preset::Live, Preset::Surround})
            QVERIFY2(graph(p, QStringLiteral("/s.sofa")).contains(QStringLiteral(",alimiter=limit=0.79:")), qPrintable(name(p)));
        QVERIFY(graph(Preset::Anime, {}).contains(QStringLiteral("dynaudnorm")));
        QVERIFY(graph(Preset::Live, {}).startsWith(QStringLiteral("highpass=")));
        QVERIFY(graph(Preset::Surround, QStringLiteral("/s.sofa")).startsWith(QStringLiteral("aformat=channel_layouts=7.1,sofalizer=")));
    }
    // mpv's %length% quoting carries the graph untouched, after the user's own filters
    void afValueKeepsTheUsersChainFirst()
    {
        const QByteArray g = graph(Preset::Live, {}).toUtf8();
        const QByteArray v = afValue("scaletempo2", Preset::Live, {});
        QCOMPARE(v, "scaletempo2,@hxmitemite-fx:lavfi=graph=%" + QByteArray::number(g.size()) + '%' + g);
        // byte length, not character count, for a non-ASCII path
        const QByteArray s = graph(Preset::Surround, QStringLiteral("/音效/h.sofa")).toUtf8();
        QVERIFY(afValue({}, Preset::Surround, QStringLiteral("/音效/h.sofa")).startsWith("@hxmitemite-fx:lavfi=graph=%" + QByteArray::number(s.size()) + '%'));
    }
    void describesTheTrack()
    {
        QCOMPARE(describe(Preset::Surround, 6), QStringLiteral("5.1 声道 → 耳机虚拟环绕"));
        QCOMPARE(describe(Preset::Surround, 8), QStringLiteral("7.1 声道 → 耳机虚拟环绕"));
        QCOMPARE(describe(Preset::Surround, 2), QStringLiteral("立体声片源, 耳机前方声像"));
        QCOMPARE(describe(Preset::Off, 6), QStringLiteral("原声"));
    }
    void bundledSofaExists() { QVERIFY2(QFile::exists(bundledSofa()), qPrintable(bundledSofa())); }
    // Each graph as lavfi parses it: a 5.1 track in, the SOFA under a path with the characters lavfi splits on
    void ffmpegRunsEveryGraph()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("no ffmpeg");
        QTemporaryDir dir;
        const QString in = dir.filePath(QStringLiteral("in.wav"));
        QVERIFY(make51(in));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("a, b's [x]; c:d"))));
        const QString sofa = dir.filePath(QStringLiteral("a, b's [x]; c:d/h.sofa"));
        QVERIFY(QFile::copy(bundledSofa(), sofa));
        for (Preset p : {Preset::Anime, Preset::Live, Preset::Surround}) {
            const QString out = dir.filePath(name(p) + QStringLiteral(".wav"));
            QByteArray err;
            QVERIFY2(ffmpeg({QStringLiteral("-i"), in, QStringLiteral("-af"), graph(p, sofa), out}, &err),
                     qPrintable(name(p) + QStringLiteral(": ") + QString::fromUtf8(err)));
            QCOMPARE(channels(out), p == Preset::Surround ? 2 : 6);
        }
    }
    // A real player on a 5.1 file: presets swap in and out while it plays, the user's own `af` stays in front
    void playerSwitchesLive()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty())
            QSKIP("no ffmpeg");
        QTemporaryDir dir;
        const QString in = dir.filePath(QStringLiteral("in.wav"));
        QVERIFY(make51(in));
        MpvCore core({.headless = true});
        QVERIFY(core.isValid());
        mpv_handle *h = core.handle().get();
        mpv_set_property_string(h, "af", "volume=volume=1");
        QSignalSpy loaded(&core, &MpvCore::fileLoaded);
        core.load(in);
        QVERIFY(loaded.wait(10000));
        QTRY_COMPARE_WITH_TIMEOUT(prop(h, "audio-out-params/channel-count"), QByteArray("6"), 5000);
        core.setAudioFx(Preset::Surround);
        QVERIFY(prop(h, "af").contains("@hxmitemite-fx"));
        QVERIFY(prop(h, "af").startsWith("volume"));
        QTRY_COMPARE_WITH_TIMEOUT(core.audioFxInfo(), QStringLiteral("5.1 声道 → 耳机虚拟环绕"), 5000);
        // sofalizer really runs: mpv now outputs two channels (a graph mpv cannot build leaves the old chain)
        QTRY_COMPARE_WITH_TIMEOUT(prop(h, "audio-out-params/channel-count"), QByteArray("2"), 5000);
        core.setAudioFx(Preset::Anime);
        QVERIFY(prop(h, "af").contains("dynaudnorm"));
        core.setAudioFx(Preset::Off);
        QVERIFY(!prop(h, "af").contains("@hxmitemite-fx"));
        QTRY_COMPARE_WITH_TIMEOUT(prop(h, "audio-out-params/channel-count"), QByteArray("6"), 5000);
        QVERIFY(prop(h, "af").startsWith("volume"));
        QCOMPARE(prop(h, "path"), in.toUtf8()); // same file throughout: no reload
    }
};

QTEST_GUILESS_MAIN(TstAudioFx)
#include "tst_audiofx.moc"
