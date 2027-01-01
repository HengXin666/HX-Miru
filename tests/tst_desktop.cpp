// HX-MiteMite on a real session bus (run under dbus-run-session): MPRIS2 properties, methods, Seeked and the name that
// comes and goes with the video; the idle inhibition against stand-in portal and ScreenSaver services; org.hx.MiteMite1
// Status, Open and GrabFrame with their errors; SIGTERM reaching the event loop and the progress it saves. Calls go
// out on a second connection, as another program's would
#include "ControlBus.h"
#include "DesktopBus.h"
#include "IdleInhibitor.h"
#include "MediaSession.h"
#include "MpvCore.h"
#include "Mpris.h"
#include "ProgressStore.h"
#include "QuitGuard.h"
#include "testutil.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <csignal>
#include <memory>

using namespace mitemite;

namespace {

const QString kMpris = Mpris::kService;
const QString kPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");

// org.freedesktop.ScreenSaver as KDE's PowerDevil answers it
class FakeScreenSaver : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")

public:
    int inhibits = 0;
    QList<uint> released;

public slots:
    uint Inhibit(const QString &, const QString &) { ++inhibits; return 41 + uint(inhibits); }
    void UnInhibit(uint cookie) { released << cookie; }
};

class FakeRequest : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Request")

public:
    int closed = 0;

public slots:
    void Close() { ++closed; }
};

// org.freedesktop.portal.Inhibit: each call hands out a Request object that Close releases
class FakePortal : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Inhibit")

public:
    explicit FakePortal(QDBusConnection bus) : m_bus(bus) {}
    uint lastFlags = 0;
    QString lastReason;
    FakeRequest request;

public slots:
    QDBusObjectPath Inhibit(const QString &, uint flags, const QVariantMap &options)
    {
        lastFlags = flags;
        lastReason = options.value(QStringLiteral("reason")).toString();
        const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/test/h1");
        m_bus.registerObject(path, &request, QDBusConnection::ExportAllSlots);
        return QDBusObjectPath(path);
    }

private:
    QDBusConnection m_bus;
};

// Seeked arrives here through the client connection
class SeekedSink : public QObject
{
    Q_OBJECT

public:
    QList<qlonglong> positions;

public slots:
    void onSeeked(qlonglong us) { positions << us; }
};

} // namespace

class TstDesktop : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    QString m_video;
    std::unique_ptr<MpvCore> m_core;
    int m_clients = 0;

    QDBusConnection client()
    {
        return QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("client%1").arg(++m_clients));
    }

    // the service lives on this thread: wait with the event loop running
    static QDBusMessage call(QDBusConnection &bus, const QString &service, const QString &path, const QString &iface,
                             const QString &method, const QVariantList &args = {})
    {
        QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
        m.setArguments(args);
        return bus.call(m, QDBus::BlockWithGui, 30000);
    }
    static QVariant prop(QDBusConnection &bus, const QString &name, const QString &iface = kPlayer)
    {
        const QDBusMessage r = call(bus, kMpris, Mpris::kObjectPath, kProps, QStringLiteral("Get"), {iface, name});
        return r.type() == QDBusMessage::ReplyMessage ? r.arguments().value(0).value<QDBusVariant>().variant() : QVariant();
    }
    static void setProp(QDBusConnection &bus, const QString &name, const QVariant &v)
    {
        call(bus, kMpris, Mpris::kObjectPath, kProps, QStringLiteral("Set"), {kPlayer, name, QVariant::fromValue(QDBusVariant(v))});
    }
    static QVariantMap metadata(QDBusConnection &bus)
    {
        const QVariant v = prop(bus, QStringLiteral("Metadata"));
        return qdbus_cast<QVariantMap>(v);
    }

    void startCore()
    {
        MpvOptions o;
        o.headless = true;
        o.loadUserConfig = false;
        o.stateDir = m_tmp.filePath("mpv-state");
        m_core = std::make_unique<MpvCore>(o);
        QSignalSpy loaded(m_core.get(), &MpvCore::fileLoaded);
        m_core->load(m_video);
        QVERIFY(loaded.wait(10000));
        m_core->setPaused(false);
        QTRY_VERIFY_WITH_TIMEOUT(m_core->duration() > 0 && !m_core->paused(), 5000);
    }

private slots:
    void initTestCase()
    {
        if (!QDBusConnection::sessionBus().isConnected())
            QSKIP("no session bus: run under dbus-run-session");
        QVERIFY(m_tmp.isValid());
        qputenv("XDG_CACHE_HOME", QFile::encodeName(m_tmp.filePath("cache")));
        m_video = m_tmp.filePath("episode.mp4");
        if (!testutil::makeVideo(m_video, 30.0))
            QSKIP("ffmpeg not available to make a test video");
    }

    void init() { startCore(); }
    void cleanup() { m_core.reset(); }

    void mprisPlayerOverTheBus()
    {
        MediaSession session;
        session.setAlbum(QStringLiteral("测试番"));
        session.setCanNext(true);
        QSignalSpy next(&session, &MediaSession::nextRequested);
        QSignalSpy stop(&session, &MediaSession::stopRequested);
        int raised = 0;
        Mpris mpris(&session, {[&] { ++raised; }, {}, {}}, QDBusConnection::sessionBus(), m_tmp.filePath("covers"));
        QDBusConnection bus = client();
        QVERIFY(!bus.interface()->isServiceRegistered(kMpris)); // nothing open yet: no media card

        session.attach(m_core.get());
        QTRY_VERIFY_WITH_TIMEOUT(bus.interface()->isServiceRegistered(kMpris), 5000);
        QCOMPARE(prop(bus, "Identity", "org.mpris.MediaPlayer2").toString(), QStringLiteral("HX-MiteMite"));
        QCOMPARE(prop(bus, "DesktopEntry", "org.mpris.MediaPlayer2").toString(), QStringLiteral("hx-mitemite"));
        QCOMPARE(prop(bus, "PlaybackStatus").toString(), QStringLiteral("Playing"));
        QCOMPARE(prop(bus, "CanGoNext").toBool(), true);
        QCOMPARE(prop(bus, "CanGoPrevious").toBool(), false);
        QCOMPARE(prop(bus, "CanSeek").toBool(), true);

        QVariantMap md = metadata(bus);
        QCOMPARE(md.value("xesam:title").toString(), QStringLiteral("episode"));
        QCOMPARE(md.value("xesam:album").toString(), QStringLiteral("测试番"));
        QVERIFY(qAbs(md.value("mpris:length").toLongLong() - 30'000'000) < 200'000);
        const QDBusObjectPath track = qdbus_cast<QDBusObjectPath>(md.value("mpris:trackid"));
        QVERIFY(track.path().startsWith("/org/hx/MiteMite1/track/t"));

        // the cover is a frame of the video, written to the cache a moment after it opened
        QTRY_VERIFY_WITH_TIMEOUT(metadata(bus).contains("mpris:artUrl"), 15000);
        const QString cover = QUrl(metadata(bus).value("mpris:artUrl").toString()).toLocalFile();
        QVERIFY2(QImage(cover).size() == QSize(64, 48), qPrintable(cover));

        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "Pause");
        QTRY_VERIFY_WITH_TIMEOUT(m_core->paused(), 3000);
        QCOMPARE(prop(bus, "PlaybackStatus").toString(), QStringLiteral("Paused"));
        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "PlayPause");
        QTRY_VERIFY_WITH_TIMEOUT(!m_core->paused(), 3000);

        setProp(bus, "Volume", 0.5);
        QTRY_COMPARE_WITH_TIMEOUT(m_core->volume(), 50.0, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(prop(bus, "Volume").toDouble(), 0.5, 3000);
        setProp(bus, "Rate", 1.5);
        QTRY_COMPARE_WITH_TIMEOUT(m_core->speed(), 1.5, 3000);
        setProp(bus, "Rate", 10.0); // past MaximumRate
        QTRY_COMPARE_WITH_TIMEOUT(m_core->speed(), 4.0, 3000);
        QCOMPARE(prop(bus, "MaximumRate").toDouble(), 4.0);
        setProp(bus, "Rate", 1.0);

        SeekedSink sink;
        QVERIFY(bus.connect(QString(), Mpris::kObjectPath, kPlayer, "Seeked", &sink, SLOT(onSeeked(qlonglong))));
        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "SetPosition",
             {QVariant::fromValue(track), QVariant::fromValue(qlonglong(20'000'000))});
        QTRY_VERIFY_WITH_TIMEOUT(!sink.positions.isEmpty(), 5000);
        QVERIFY2(qAbs(sink.positions.last() - 20'000'000) < 1'000'000, qPrintable(QString::number(sink.positions.last())));
        QVERIFY(prop(bus, "Position").toLongLong() >= 19'000'000);
        // a wrong track id is ignored, as the spec says
        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "SetPosition",
             {QVariant::fromValue(QDBusObjectPath("/org/hx/MiteMite1/track/tother")), QVariant::fromValue(qlonglong(1'000'000))});
        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "Seek", {QVariant::fromValue(qlonglong(-10'000'000))});
        QTRY_VERIFY_WITH_TIMEOUT(m_core->position() < 15.0 && m_core->position() > 8.0, 5000);

        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "Next");
        QTRY_COMPARE_WITH_TIMEOUT(next.size(), 1, 3000);
        call(bus, kMpris, Mpris::kObjectPath, "org.mpris.MediaPlayer2", "Raise");
        QTRY_COMPARE_WITH_TIMEOUT(raised, 1, 3000);
        call(bus, kMpris, Mpris::kObjectPath, kPlayer, "Stop");
        QTRY_COMPARE_WITH_TIMEOUT(stop.size(), 1, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(m_core->paused(), 3000);

        // the page let go of the player: the card goes away a moment later, and so does the cover
        session.attach(nullptr);
        QCOMPARE(prop(bus, "PlaybackStatus").toString(), QStringLiteral("Stopped"));
        QTRY_VERIFY_WITH_TIMEOUT(!bus.interface()->isServiceRegistered(kMpris), 5000);
        QVERIFY(!QFile::exists(cover));
    }

    void inhibitFallsBackToScreenSaver()
    {
        QDBusConnection fake = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "fake-ss");
        FakeScreenSaver ss;
        QVERIFY(fake.registerObject("/ScreenSaver", &ss, QDBusConnection::ExportAllSlots));
        QVERIFY(fake.registerService("org.freedesktop.ScreenSaver"));

        MediaSession session;
        IdleInhibitor inhibitor(&session, QDBusConnection::sessionBus(), 100);
        QVERIFY(!inhibitor.held());
        session.attach(m_core.get()); // playing
        QTRY_VERIFY_WITH_TIMEOUT(inhibitor.held(), 8000);
        QCOMPARE(inhibitor.backend(), IdleInhibitor::Backend::ScreenSaver);
        QCOMPARE(ss.inhibits, 1);

        session.pause();
        QTRY_VERIFY_WITH_TIMEOUT(!inhibitor.held(), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(ss.released, QList<uint>{42}, 3000);
        session.play();
        QTRY_VERIFY_WITH_TIMEOUT(inhibitor.held(), 3000);
        QCOMPARE(ss.inhibits, 2);
        session.attach(nullptr); // left the player
        QTRY_COMPARE_WITH_TIMEOUT(ss.released.size(), 2, 3000);

        fake.unregisterService("org.freedesktop.ScreenSaver");
        QDBusConnection::disconnectFromBus("fake-ss");
    }

    void inhibitPrefersPortal()
    {
        QDBusConnection fake = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "fake-portal");
        FakePortal portal(fake);
        FakeScreenSaver ss;
        QVERIFY(fake.registerObject("/org/freedesktop/portal/desktop", &portal, QDBusConnection::ExportAllSlots));
        QVERIFY(fake.registerService("org.freedesktop.portal.Desktop"));
        QVERIFY(fake.registerObject("/ScreenSaver", &ss, QDBusConnection::ExportAllSlots));
        QVERIFY(fake.registerService("org.freedesktop.ScreenSaver"));

        MediaSession session;
        {
            IdleInhibitor inhibitor(&session, QDBusConnection::sessionBus(), 100);
            session.attach(m_core.get());
            QTRY_VERIFY_WITH_TIMEOUT(inhibitor.held(), 8000);
            QCOMPARE(inhibitor.backend(), IdleInhibitor::Backend::Portal);
            QCOMPARE(portal.lastFlags, 8u); // idle
            QVERIFY(!portal.lastReason.isEmpty());
            QCOMPARE(ss.inhibits, 0);
        } // quitting while playing lets go at once
        QTRY_COMPARE_WITH_TIMEOUT(portal.request.closed, 1, 3000);

        fake.unregisterService("org.freedesktop.portal.Desktop");
        fake.unregisterService("org.freedesktop.ScreenSaver");
        QDBusConnection::disconnectFromBus("fake-portal");
    }

    void mitemite1StatusOpenGrabFrame()
    {
        MediaSession session;
        QStringList opened;
        ControlBus control(&session, [&](const QString &p) { opened << p; }, QDBusConnection::sessionBus());
        QVERIFY(control.registered());
        QDBusConnection bus = client();
        const QString svc = ControlBus::kService, path = ControlBus::kObjectPath, iface = "org.hx.MiteMite1";

        auto status = [&] {
            const QDBusMessage r = call(bus, svc, path, iface, "Status");
            return QJsonDocument::fromJson(r.arguments().value(0).toString().toUtf8()).object();
        };
        QCOMPARE(status().value("state").toString(), QStringLiteral("stopped"));
        QDBusMessage r = call(bus, svc, path, iface, "GrabFrame", {m_tmp.filePath("none.png")});
        QCOMPARE(r.errorName(), QStringLiteral("org.hx.MiteMite1.Error.NoVideo"));

        session.attach(m_core.get());
        m_core->seek(12.0, false, true);
        QTRY_VERIFY_WITH_TIMEOUT(m_core->position() >= 12.0, 5000);
        const QJsonObject s = status();
        QCOMPARE(s.value("state").toString(), QStringLiteral("playing"));
        QCOMPARE(s.value("file").toString(), m_video);
        QCOMPARE(s.value("paused").toBool(), false);
        QVERIFY(qAbs(s.value("duration").toDouble() - 30.0) < 0.2);
        QVERIFY(s.value("position").toDouble() >= 12.0);

        const QString out = m_tmp.filePath("frame.png");
        r = call(bus, svc, path, iface, "GrabFrame", {out});
        QCOMPARE(r.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(r.arguments().value(0).toString(), out);
        QCOMPARE(QImage(out).size(), QSize(64, 48));

        for (const QString &bad : {QStringLiteral("/etc/mitemite.png"), QStringLiteral("frame.png"),
                                   m_tmp.filePath("frame.sh"), m_tmp.filePath("missing/dir/frame.png")}) {
            r = call(bus, svc, path, iface, "GrabFrame", {bad});
            QVERIFY2(r.errorName() == QStringLiteral("org.hx.MiteMite1.Error.InvalidPath"), qPrintable(bad));
        }

        QCOMPARE(call(bus, svc, path, iface, "Open", {m_video}).arguments().value(0).toBool(), true);
        QCOMPARE(opened, QStringList{m_video});
        r = call(bus, svc, path, iface, "Open", {m_tmp.filePath("nope.mkv")});
        QCOMPARE(r.errorName(), QStringLiteral("org.hx.MiteMite1.Error.InvalidPath"));
        QCOMPARE(opened.size(), 1);
    }

    // DesktopBus holds all three at once on one connection
    void desktopBusTogether()
    {
        MediaSession session;
        DesktopBus desktop(&session, {});
        QDBusConnection bus = client();
        QVERIFY(bus.interface()->isServiceRegistered(ControlBus::kService));
        session.attach(m_core.get());
        QTRY_VERIFY_WITH_TIMEOUT(bus.interface()->isServiceRegistered(kMpris), 5000);
    }

    void sigtermReachesTheLoopAndProgressSaves()
    {
        QuitGuard guard;
        QVERIFY(guard.installed());
        QSignalSpy quit(&guard, &QuitGuard::quitRequested);
        ::raise(SIGTERM);
        QVERIFY(quit.wait(3000));
        QCOMPARE(quit.first().first().toInt(), int(SIGTERM));

        MediaSession session;
        const QString state = m_tmp.filePath("state");
        QVERIFY(!session.saveProgress(true, state)); // nothing open
        session.attach(m_core.get());
        m_core->seek(7.0, false, true);
        QTRY_VERIFY_WITH_TIMEOUT(m_core->position() >= 7.0, 5000);
        QVERIFY(session.saveProgress(true, state));
        const WatchProgress p = ProgressStore(state).get(m_video);
        QVERIFY2(p.position >= 7.0, qPrintable(QString::number(p.position)));
        QVERIFY(qAbs(p.duration - 30.0) < 0.2);
    }
};

QTEST_MAIN(TstDesktop)
#include "tst_desktop.moc"
