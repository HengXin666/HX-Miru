// hx-mitemite [file|dir]: image viewer and anime player. Options:
//   --theme dark|light        start in this theme (saved for next time)
//   --screenshot-dir DIR      with --screenshot-all: render viewer, grid, classify panel, player and anime list
//   --screenshot-all          in dark and light to DIR/<theme>-<NN>-<name>.png, then quit
//   --shot-data DIR           fixtures for the shots (scripts/shot-data.sh makes them)
//   --bench-switch DIR        hold → through the images of DIR and print time to first pixels and to sharp
//   --bench-pages DIR         switch the main pages (看图, 网格, 最近播放, 番剧, 设置) every second over the images of DIR
//                             and print each switch's frame times (PageBench.h); --bench-rounds N (3)
//   --bench-open PATH         from a cold thumbnail cache: time to the first image and to every visible thumbnail;
//                             a video prints the open trace (HX_MITEMITE_TRACE_OPEN, src/core/OpenTrace.h)
//   --new-window              do not hand the file to a running HX-MiteMite
//   --self-test [file...]     check QML, libvips and libmpv on the given images and videos without a window, then quit
#include "DesktopBus.h"
#include "LegacyDirs.h"
#include "MediaSession.h"
#include "MiteMiteTypes.h"
#include "MpvItem.h"
#include "OpenTrace.h"
#include "QuitGuard.h"
#include "ui/LoadBench.h"
#include "ui/MiteMiteApp.h"
#include "ui/PageBench.h"
#include "ui/SingleInstance.h"
#include "ui/SelfTest.h"
#include "ui/Shooter.h"
#include "ui/SwitchBench.h"

#include <HxUi/HxUi.h>
#include <update/swap_guard.h>
#include <update/release_feed.h>
#include <update/updater.h>

#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStandardPaths>

#include <clocale>
#include <memory>

namespace {

struct Cli
{
    mitemite::StartOptions start;
    QString shotDir;
    QString benchDir;
    QString loadBench;
    QString pageBench;
    int benchRounds = 3;
    int benchSteps = 20;
    int benchIntervalMs = 150;
    bool selfTest = false;
    bool newWindow = false;
    QStringList files;
};

Cli parseCli(const QGuiApplication &app)
{
    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("HX-MiteMite: image viewer and anime player"));
    p.addHelpOption();
    p.addVersionOption();
    const QCommandLineOption theme(QStringLiteral("theme"), QStringLiteral("dark or light"), QStringLiteral("theme"));
    const QCommandLineOption shotDir(QStringLiteral("screenshot-dir"), QStringLiteral("where shots go"),
                                     QStringLiteral("dir"));
    const QCommandLineOption shotAll(QStringLiteral("screenshot-all"), QStringLiteral("shoot every view and quit"));
    const QCommandLineOption shotData(QStringLiteral("shot-data"), QStringLiteral("fixtures for the shots"),
                                      QStringLiteral("dir"), QStringLiteral("/tmp/mitemite-shot"));
    const QCommandLineOption bench(QStringLiteral("bench-switch"), QStringLiteral("key-hold benchmark over dir"),
                                   QStringLiteral("dir"));
    const QCommandLineOption loadBench(QStringLiteral("bench-open"), QStringLiteral("cold-load benchmark of a file or dir"),
                                       QStringLiteral("path"));
    const QCommandLineOption pageBench(QStringLiteral("bench-pages"), QStringLiteral("page-switch benchmark over dir"),
                                       QStringLiteral("dir"));
    const QCommandLineOption rounds(QStringLiteral("bench-rounds"), QStringLiteral("rounds of page switches"),
                                    QStringLiteral("n"), QStringLiteral("3"));
    const QCommandLineOption steps(QStringLiteral("bench-steps"), QStringLiteral("steps"), QStringLiteral("n"),
                                   QStringLiteral("20"));
    const QCommandLineOption interval(QStringLiteral("bench-interval"), QStringLiteral("ms per step"),
                                      QStringLiteral("ms"), QStringLiteral("150"));
    const QCommandLineOption selfTest(QStringLiteral("self-test"),
                                      QStringLiteral("check QML, libvips and libmpv on the files and quit"));
    const QCommandLineOption newWindow(QStringLiteral("new-window"), QStringLiteral("start a separate instance"));
    p.addOptions({theme, shotDir, shotAll, shotData, bench, loadBench, pageBench, rounds, steps, interval, selfTest, newWindow});
    p.addPositionalArgument(QStringLiteral("path"), QStringLiteral("image, video or directory to open"));
    p.process(app);

    Cli c;
    if (!p.positionalArguments().isEmpty())
        c.start.path = QFileInfo(p.positionalArguments().constFirst()).absoluteFilePath();
    c.start.theme = p.value(theme);
    c.start.shooting = p.isSet(shotAll) && p.isSet(shotDir);
    c.start.shotDataDir = p.value(shotData);
    c.shotDir = p.value(shotDir);
    c.benchDir = p.value(bench);
    c.benchSteps = p.value(steps).toInt();
    c.benchIntervalMs = p.value(interval).toInt();
    c.selfTest = p.isSet(selfTest);
    c.newWindow = p.isSet(newWindow);
    c.files = p.positionalArguments();
    c.loadBench = p.value(loadBench);
    c.pageBench = p.value(pageBench);
    c.benchRounds = p.value(rounds).toInt();
    if (!c.pageBench.isEmpty())
        c.start.path = QDir(c.pageBench).absolutePath();
    if (!c.benchDir.isEmpty())
        c.start.path = QDir(c.benchDir).absolutePath();
    if (!c.loadBench.isEmpty())
        c.start.path = QFileInfo(c.loadBench).absoluteFilePath();
    return c;
}

// The shooter and the bench must not touch the user's state, progress or thumbnail cache
void isolateState(const QString &tag)
{
    const QString base = QDir::temp().filePath(QStringLiteral("hx-mitemite-") + tag);
    QDir().mkpath(base);
    qputenv("XDG_STATE_HOME", QFile::encodeName(base + QStringLiteral("/state")));
    if (qEnvironmentVariableIsEmpty("MITEMITE_KEEP_CACHE"))
        qputenv("XDG_CACHE_HOME", QFile::encodeName(base + QStringLiteral("/cache")));
}

// Releases of this repository: v<release> tags (r<N> rolling builds of main are releases), the AppImage asset of
// build-appimage.sh, the ~/Apps/HX-MiteMite.AppImage link of update.sh; preferences in ~/.config/hx-mitemite/update.ini
void configureUpdates(hxui::HxUpdater &updater, hxui::HxReleaseNotes &notes, bool tool)
{
    const QString repo = QStringLiteral(MITEMITE_REPO);
    for (QObject *o : {static_cast<QObject *>(&updater), static_cast<QObject *>(&notes)}) {
        o->setProperty("owner", repo.section(QLatin1Char('/'), 0, 0));
        o->setProperty("repo", repo.section(QLatin1Char('/'), 1));
        o->setProperty("currentVersion", QStringLiteral(MITEMITE_VERSION));
        o->setProperty("revisionTag", QStringLiteral("r"));
    }
    updater.setProperty("assetPattern", QStringLiteral("HX-MiteMite-{version}-{arch}.AppImage"));
    updater.setProperty("stableLink", QStringLiteral("HX-MiteMite.AppImage"));
    updater.setProperty("urlEnv", QStringLiteral("HX_MITEMITE_UPDATE_URL"));
    updater.setProperty("handleRestart", false); // main starts the new build once the window has closed
    notes.setProperty("urlEnv", QStringLiteral("HX_MITEMITE_RELEASES_URL"));
    if (!tool) {
        updater.setSettingsFile(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                                QStringLiteral("/update.ini"));
        updater.setSettingsGroup(QStringLiteral("update"));
    }
}

} // namespace

namespace {

// `hx-mitemite [file]`, as the file manager starts it: the one launch that can hand over before Qt starts
bool plainOpen(int argc, char *argv[])
{
    return argc == 1 || (argc == 2 && argv[1][0] != '-');
}

} // namespace

int main(int argc, char *argv[])
{
    QElapsedTimer sinceStart;
    sinceStart.start();
    // a double-clicked file goes to the running instance before QGuiApplication connects to the display and loads
    // the platform plugin, which a launch that exits right away does not need
    const bool triedEarly = plainOpen(argc, argv);
    if (triedEarly) {
        const QString path = argc == 2 ? QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath() : QString();
        mitemite::trace::mark("handoff");
        if (mitemite::SingleInstance::handOff(mitemite::SingleInstance::defaultSocketPath(), path,
                                              qEnvironmentVariable("XDG_ACTIVATION_TOKEN"))) {
            mitemite::trace::mark("handoff ok");
            return 0;
        }
        mitemite::trace::mark("no running instance");
    }
    QGuiApplication app(argc, argv);
    mitemite::trace::mark("qt app");
    QGuiApplication::setApplicationName(QStringLiteral("hx-mitemite"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("HX-MiteMite"));
    QGuiApplication::setApplicationVersion(QStringLiteral(MITEMITE_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("hx-mitemite"));
    std::setlocale(LC_NUMERIC, "C"); // libmpv requires it, after QGuiApplication

    const Cli cli = parseCli(app);
    // tools (shots, benches, self-test) run on their own; a normal launch joins the running instance
    const bool tool = cli.start.shooting || !cli.benchDir.isEmpty() || !cli.loadBench.isEmpty() || !cli.pageBench.isEmpty()
        || cli.selfTest;
    mitemite::SingleInstance single(mitemite::SingleInstance::defaultSocketPath());
    if (!tool && !cli.newWindow && !triedEarly &&
        single.handOff(cli.start.path, qEnvironmentVariable("XDG_ACTIVATION_TOKEN")))
        return 0;
    // a freshly installed build counts its starts until the window is up; past the limit the previous one runs
    const QString swapRecord = tool ? QString() : hxui::update::swapRecordForAppImage(QStringLiteral("HX-MiteMite"));
    const auto guard = hxui::update::guardStartup(swapRecord, qEnvironmentVariable("APPIMAGE"));
    if (guard.verdict == hxui::update::StartupVerdict::RolledBack) {
        hxui::HxUpdater::startDetachedClean(guard.restartPath, QCoreApplication::arguments().mid(1));
        return 0;
    }
    if (cli.start.shooting) {
        isolateState(QStringLiteral("shooter"));
        qputenv("HXUI_REDUCED_MOTION", "1"); // each shot is the end state
    } else if (!cli.benchDir.isEmpty()) {
        isolateState(QStringLiteral("bench"));
    } else if (!cli.pageBench.isEmpty()) {
        isolateState(QStringLiteral("page-bench"));
    } else if (!cli.loadBench.isEmpty()) {
        isolateState(QStringLiteral("load-bench")); // a fresh cache each run unless MITEMITE_KEEP_CACHE
        if (qEnvironmentVariableIsEmpty("MITEMITE_KEEP_CACHE"))
            QDir(qEnvironmentVariable("XDG_CACHE_HOME")).removeRecursively();
    } else if (cli.selfTest) {
        isolateState(QStringLiteral("self-test"));
    } else {
        mitemite::migrateLegacyDirs(); // before anything reads the settings or the anime progress
    }

    mitemite::MpvItem::requireOpenGL(); // before the first QQuickWindow
    hxui::init(app);
    mitemite::registerQmlTypes();
    if (cli.selfTest)
        return mitemite::runSelfTest(cli.files);
    mitemite::MiteMiteApp state(cli.start);
    mitemite::MiteMiteApp::setInstance(&state);
    if (!tool && !cli.newWindow && single.listen())
        QObject::connect(&single, &mitemite::SingleInstance::received, &state, &mitemite::MiteMiteApp::handOff);
    mitemite::trace::mark("app state");

    // the player as the desktop sees it (MPRIS2, idle inhibition, org.hx.MiteMite1); SIGTERM/SIGINT/SIGHUP and the
    // session's commit save the watch position before quitting. Tools get the session but stay off the bus
    mitemite::MediaSession media;
    const auto quitApp = [&media, &state] { mitemite::quitSaving(media, state.recordHistory()); };
    mitemite::QuitGuard quitGuard;
    QObject::connect(&quitGuard, &mitemite::QuitGuard::quitRequested, &app, quitApp);
    QObject::connect(&app, &QGuiApplication::commitDataRequest, &app,
                     [&media, &state] { media.saveProgress(state.recordHistory()); });
    std::unique_ptr<mitemite::DesktopBus> desktopBus;
    if (!tool)
        desktopBus = std::make_unique<mitemite::DesktopBus>(&media, mitemite::DesktopBus::Hooks{
            [&state] { state.handOff({}, {}); }, quitApp, [&state](const QString &p) { state.handOff(p, {}); }});

    // 自动更新与更新日志 (设置 → 更新, the banner on top). Tools never read or write the user's update.ini
    hxui::HxUpdater updater;
    hxui::HxReleaseNotes releaseNotes;
    configureUpdates(updater, releaseNotes, tool);
    QQmlApplicationEngine engine; // after the objects it shows, so it goes first
    mitemite::installImageProvider(&engine);
    engine.rootContext()->setContextProperty(QStringLiteral("Updater"), &updater);
    engine.rootContext()->setContextProperty(QStringLiteral("ReleaseNotes"), &releaseNotes);
    engine.rootContext()->setContextProperty(QStringLiteral("MediaSession"), &media);
    engine.rootContext()->setContextProperty(QStringLiteral("MiteMiteBuild"),
        QVariantMap{{QStringLiteral("version"), QStringLiteral(MITEMITE_VERSION)},
                    {QStringLiteral("commit"), QStringLiteral(MITEMITE_COMMIT)},
                    {QStringLiteral("date"), QStringLiteral(MITEMITE_BUILD_DATE)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.loadFromModule("HxMiteMite.App", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    hxui::update::confirmSwap(swapRecord);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    mitemite::trace::mark("qml loaded");
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [] { mitemite::trace::mark("window frame"); });

    if (cli.start.shooting) {
        auto *shooter = new mitemite::Shooter(window, cli.shotDir, &app);
        QObject::connect(shooter, &mitemite::Shooter::finished, &app, [](int fails) { QCoreApplication::exit(fails ? 2 : 0); });
        shooter->start();
    } else if (!cli.benchDir.isEmpty()) {
        auto *bench = new mitemite::SwitchBench(window, cli.benchSteps, cli.benchIntervalMs, &app);
        QObject::connect(bench, &mitemite::SwitchBench::finished, &app, [] { QCoreApplication::exit(0); });
        bench->start();
    } else if (!cli.pageBench.isEmpty()) {
        auto *bench = new mitemite::PageBench(window, cli.start.path, cli.benchRounds, &app);
        QObject::connect(bench, &mitemite::PageBench::finished, &app, [] { QCoreApplication::exit(0); });
        bench->start();
    } else if (!cli.loadBench.isEmpty()) {
        auto *bench = new mitemite::LoadBench(window, cli.start.path, sinceStart, &app);
        QObject::connect(bench, &mitemite::LoadBench::finished, &app, [](int stuck) { QCoreApplication::exit(stuck ? 3 : 0); });
        bench->start();
    }
    // 立即重启: the window closes (saving the player's progress), then the new build starts without this one's
    // single-instance socket
    QString restartWith;
    QObject::connect(&updater, &hxui::HxUpdater::restartRequested, &app, [&restartWith](const QString &path) {
        restartWith = path;
    });
    const int rc = app.exec();
    if (!restartWith.isEmpty()) {
        single.close();
        hxui::HxUpdater::startDetachedClean(restartWith);
    }
    return rc;
}
