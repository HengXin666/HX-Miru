#include "SelfTest.h"

#include "ImageDecoder.h"
#include "Interpolation.h"
#include "MediaTypes.h"
#include "MpvCore.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QTimer>

#include <mpv/client.h>

#include <cmath>
#include <cstdio>

namespace mitemite {
namespace {

struct Check
{
    QString name;
    bool ok = false;
    QString detail;
};

Check checkQml()
{
    QQmlEngine engine;
    QQmlComponent main(&engine);
    main.loadFromModule("HxMiteMite.App", "Main", QQmlComponent::PreferSynchronous);
    if (main.isReady())
        return {QStringLiteral("qml"), true, QStringLiteral("HxMiteMite.App/Main compiled")};
    return {QStringLiteral("qml"), false, main.errorString().trimmed()};
}

Check checkImage(const QString &path)
{
    const DecodeResult r = decoder::decodeFit(path, QSize(256, 256));
    const QString name = QStringLiteral("image ") + QFileInfo(path).fileName();
    if (r.image.isNull())
        return {name, false, r.error};
    const QString detail = QStringLiteral("%1x%2 from %3x%4 via %5")
                               .arg(r.image.width())
                               .arg(r.image.height())
                               .arg(r.sourceSize.width())
                               .arg(r.sourceSize.height())
                               .arg(r.viaVips ? QStringLiteral("libvips") : QStringLiteral("QImageReader"));
    return {name, r.viaVips, detail};
}

// Waits for the duration, which mpv reports once the demuxer and decoders opened the file
Check checkVideo(const QString &path, const QString &stateDir)
{
    const QString name = QStringLiteral("video ") + QFileInfo(path).fileName();
    MpvOptions options;
    options.headless = true;
    options.stateDir = stateDir;
    MpvCore core(options);
    if (!core.isValid())
        return {name, false, QStringLiteral("mpv_create failed")};

    QEventLoop loop;
    QString failure;
    QObject::connect(&core, &MpvCore::durationChanged, &loop, [&] {
        if (core.duration() > 0)
            loop.quit();
    });
    QObject::connect(&core, &MpvCore::endFile, &loop, [&](const QString &reason) {
        failure = QStringLiteral("end-file: ") + reason;
        loop.quit();
    });
    QObject::connect(&core, &MpvCore::errorOccurred, &loop, [&](const QString &message) {
        failure = message;
        loop.quit();
    });
    QTimer::singleShot(15000, &loop, [&] {
        failure = QStringLiteral("no duration after 15 s");
        loop.quit();
    });
    core.load(path);
    if (core.duration() <= 0 && failure.isEmpty())
        loop.exec();
    if (core.duration() <= 0)
        return {name, false, failure};
    return {name, true,
            QStringLiteral("%1 s, %2 video / %3 audio tracks")
                .arg(core.duration(), 0, 'f', 1)
                .arg(core.videoTracks().size())
                .arg(core.audioTracks().size())};
}

// 补帧 end to end on one video: the bundled Python, VapourSynth, the RIFE plugin and its model through mpv's
// vapoursynth filter, passed when the filter's output runs at twice the source frame rate. The governor is not
// involved (tst_enhance covers it): CI renders RIFE on a CPU Vulkan driver, far below real time
Check checkInterpolation(const QString &path, const QString &stateDir)
{
    const QString name = QStringLiteral("interpolation ") + QFileInfo(path).fileName();
    const auto bundle = interp::bundled();
    if (!bundle)
        return {name, true, QStringLiteral("skipped: this libmpv has no VapourSynth or RIFE is not bundled")};
    if (!interp::prepareRuntime())
        return {name, false, QStringLiteral("the bundled Python did not start")};
    MpvOptions options;
    options.headless = true;
    options.stateDir = stateDir;
    MpvCore core(options);
    mpv_handle *h = core.handle().get();
    const QByteArray vf = interp::filter(*bundle, interp::Model::Anime, 2, {});
    if (mpv_set_property_string(h, "vf", vf.constData()) < 0)
        return {name, false, QStringLiteral("mpv rejected vf=") + QString::fromUtf8(vf)};
    QEventLoop loop;
    QString failure;
    double source = 0, output = 0;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        mpv_get_property(h, "container-fps", MPV_FORMAT_DOUBLE, &source);
        mpv_get_property(h, "estimated-vf-fps", MPV_FORMAT_DOUBLE, &output);
        if (source > 0 && output > 0 && std::abs(output / source - 2.0) < 0.1)
            loop.quit();
    });
    QObject::connect(&core, &MpvCore::endFile, &loop, [&](const QString &reason) {
        failure = QStringLiteral("end-file (%1) before the filter ran at 2x").arg(reason);
        loop.quit();
    });
    QTimer::singleShot(120000, &loop, [&] {
        failure = QStringLiteral("no 2x output after 120 s");
        loop.quit();
    });
    poll.start(200);
    core.load(path);
    loop.exec();
    char *active = mpv_get_property_string(h, "vf");
    const bool kept = active && QByteArray(active).contains("vapoursynth");
    mpv_free(active);
    if (!failure.isEmpty() || !kept)
        return {name, false, failure.isEmpty() ? QStringLiteral("mpv dropped the vapoursynth filter") : failure};
    return {name, true, QStringLiteral("%1 fps in, %2 fps out (RIFE 4.6)").arg(source, 0, 'f', 2).arg(output, 0, 'f', 2)};
}

} // namespace

int runSelfTest(const QStringList &files)
{
    QTemporaryDir state;
    QList<Check> checks{{QStringLiteral("libvips"), true, decoder::backendInfo()}, checkQml()};
    for (const QString &f : files) {
        const QString path = QFileInfo(f).absoluteFilePath();
        switch (kindOf(path)) {
        case MediaKind::Image:
            checks.append(checkImage(path));
            break;
        case MediaKind::Video:
            checks.append(checkVideo(path, state.filePath(QStringLiteral("mpv"))));
            checks.append(checkInterpolation(path, state.filePath(QStringLiteral("mpv"))));
            break;
        case MediaKind::Other:
            checks.append({QFileInfo(path).fileName(), false, QStringLiteral("neither image nor video")});
            break;
        }
    }
    int failed = 0;
    for (const Check &c : checks) {
        failed += c.ok ? 0 : 1;
        std::printf("[self-test] %s %s: %s\n", c.ok ? "ok  " : "FAIL", qPrintable(c.name), qPrintable(c.detail));
    }
    std::printf("[self-test] %s\n", failed ? "failed" : "passed");
    std::fflush(stdout);
    return failed ? 1 : 0;
}

} // namespace mitemite
