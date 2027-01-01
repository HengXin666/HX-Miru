// mitemite-bus-host <video>: HX-MiteMite's session-bus side around a headless libmpv, no window, for
// tests/dbus/smoke.sh. It wires DesktopBus and QuitGuard as main.cpp does; what would reach the window (raise, open,
// next) is printed on stdout instead. Progress goes to $XDG_STATE_HOME/hx-mitemite, covers to $XDG_CACHE_HOME
#include "DesktopBus.h"
#include "MediaSession.h"
#include "MpvCore.h"
#include "QuitGuard.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextStream>

#include <clocale>
#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    if (argc < 2) {
        std::fprintf(stderr, "usage: mitemite-bus-host <video>\n");
        return 2;
    }
    auto say = [](const QString &line) {
        QTextStream(stdout) << line << Qt::endl;
    };
    mitemite::MpvOptions o;
    o.headless = true;
    o.loadUserConfig = false;
    o.stateDir = QDir::temp().filePath(QStringLiteral("mitemite-bus-host-mpv"));
    mitemite::MpvCore core(o);
    mitemite::MediaSession media;
    media.setAlbum(QStringLiteral("测试番"));
    media.setCanNext(true);
    QObject::connect(&media, &mitemite::MediaSession::nextRequested, [&] { say(QStringLiteral("next")); });
    QObject::connect(&media, &mitemite::MediaSession::previousRequested, [&] { say(QStringLiteral("previous")); });

    const auto quit = [&media] { mitemite::quitSaving(media, true); };
    mitemite::QuitGuard guard;
    QObject::connect(&guard, &mitemite::QuitGuard::quitRequested, &app, [&](int sig) {
        say(QStringLiteral("signal %1").arg(sig));
        quit();
    });
    mitemite::DesktopBus bus(&media, {[&] { say(QStringLiteral("raise")); }, quit,
                                      [&](const QString &p) { say(QStringLiteral("open ") + p); }});

    bool announced = false;
    QObject::connect(&core, &mitemite::MpvCore::fileLoaded, &app, [&] {
        core.setPaused(false);
        media.attach(&core);
        if (!announced)
            say(QStringLiteral("ready"));
        announced = true;
    });
    core.load(QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath());
    const int rc = app.exec();
    say(QStringLiteral("exit %1").arg(rc));
    return rc;
}
