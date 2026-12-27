#include "SelfTest.h"

#include "ImageDecoder.h"
#include "MediaTypes.h"
#include "MpvCore.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

namespace miru {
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
    main.loadFromModule("HxMiru.App", "Main", QQmlComponent::PreferSynchronous);
    if (main.isReady())
        return {QStringLiteral("qml"), true, QStringLiteral("HxMiru.App/Main compiled")};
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

} // namespace miru
