// App glue: start mode by path, home page and 番剧 switch, recent list, trash with undo, ThumbnailGrid roles over a DirModel, anime shelf labels
#include "AnimeLibrary.h"
#include "AnimeShelf.h"
#include "DirModel.h"
#include "MediaListModel.h"
#include "MiteMiteApp.h"
#include "ProgressStore.h"
#include "RecentShelf.h"
#include "SingleInstance.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <thread>

namespace {

bool touch(const QString &path, const QByteArray &data = "x")
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

class TstUi : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        qputenv("LC_ALL", "en_US.UTF-8"); // natural sort needs a real collation locale
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_tmp.filePath("data"))); // trash lives below it
        qputenv("XDG_STATE_HOME", QFile::encodeName(m_tmp.filePath("state")));
        QDir().mkpath(m_tmp.filePath("pics"));
        QImage img(64, 48, QImage::Format_RGB32);
        img.fill(Qt::blue);
        QVERIFY(img.save(m_tmp.filePath("pics/a2.png")));
        QVERIFY(img.save(m_tmp.filePath("pics/a10.png")));
        QVERIFY(touch(m_tmp.filePath("pics/clip.mkv")));
    }

    void startMode()
    {
        auto mode = [](const QString &p) {
            mitemite::StartOptions o;
            o.path = p;
            o.shooting = true; // a scratch settings file
            return mitemite::MiteMiteApp(o).startMode();
        };
        QCOMPARE(mode({}), QStringLiteral("grid")); // a bare launch opens the folder home, not 番剧
        QCOMPARE(mode(m_tmp.filePath("pics")), QStringLiteral("grid"));
        QCOMPARE(mode(m_tmp.filePath("pics/a2.png")), QStringLiteral("viewer"));
        QCOMPARE(mode(m_tmp.filePath("pics/clip.mkv")), QStringLiteral("player"));
    }

    // 主页 follows 设置 → 通用, and 番剧 only when it is shown and has a root
    void homePage()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        QSignalSpy changed(&app, &mitemite::MiteMiteApp::settingsChanged);
        QCOMPARE(app.homePage(), QStringLiteral("folder"));
        QCOMPARE(app.homeView(), QStringLiteral("grid"));
        app.setHomePage(QStringLiteral("recent"));
        QCOMPARE(app.homeView(), QStringLiteral("recent"));
        QCOMPARE(app.startMode(), QStringLiteral("recent"));

        app.setHomePage(QStringLiteral("anime"));
        app.setAnimeRoot(QString());
        if (!app.animeRoot().isEmpty())
            QSKIP("~/Videos/Anime exists here, so 番剧 always has a root");
        QVERIFY(!app.animeReady());
        QCOMPARE(app.homeView(), QStringLiteral("grid")); // picked but not set up: the folder instead
        app.setAnimeRoot(m_tmp.path());
        QVERIFY(app.animeReady());
        QCOMPARE(app.homeView(), QStringLiteral("anime"));
        app.setAnimeEnabled(false); // hidden: never home
        QVERIFY(!app.animeReady());
        QCOMPARE(app.homeView(), QStringLiteral("grid"));
        QVERIFY(changed.count() >= 4);

        app.setHomePage(QStringLiteral("nonsense"));
        QCOMPARE(app.homePage(), QStringLiteral("folder"));
    }

    void homeDir()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        const QString pics = m_tmp.filePath("pics");
        app.rememberFolder(pics);
        QCOMPARE(app.homeDir(), pics); // the last folder shown
        app.setHomeFolder(m_tmp.path());
        QCOMPARE(app.homeDir(), QDir(m_tmp.path()).absolutePath()); // a fixed one wins
        app.setHomeFolder(m_tmp.filePath("gone"));
        QCOMPARE(app.homeDir(), pics); // a fixed folder that vanished falls back
        app.rememberFolder(m_tmp.filePath("gone"));
        app.setHomeFolder(QString());
        QVERIFY(QFileInfo(app.homeDir()).isDir()); // always somewhere that exists
    }

    // 最近播放: newest first, missing files left out, badge from the progress
    void recentShelf()
    {
        QTemporaryDir state;
        QVERIFY(state.isValid());
        const QString a = m_tmp.filePath("pics/clip.mkv");
        const QString b = m_tmp.filePath("pics/older.mkv");
        QVERIFY(touch(b));
        const auto entry = [](double pos, double dur, bool fin, const char *when) {
            return QJsonObject{{"position", pos}, {"duration", dur}, {"finished", fin}, {"updated", when}};
        };
        const QJsonObject files{{a, entry(600, 1200, false, "2026-12-30T10:00:00Z")},
                                {b, entry(1190, 1200, true, "2026-12-29T10:00:00Z")},
                                {m_tmp.filePath("pics/deleted.mkv"), entry(5, 100, false, "2026-12-31T10:00:00Z")}};
        QFile f(state.filePath("progress.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{"version", 1}, {"files", files}}).toJson());
        f.close();

        mitemite::ProgressStore store(state.path());
        const auto all = store.recent(2);
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).path, m_tmp.filePath("pics/deleted.mkv"));
        QCOMPARE(all.at(1).path, a);

        mitemite::RecentShelf shelf(nullptr, state.path());
        QCOMPARE(shelf.rowCount(), 2);
        QCOMPARE(shelf.get(0).value("path").toString(), a);
        QCOMPARE(shelf.get(0).value("badge").toString(), QStringLiteral("50%"));
        QCOMPARE(shelf.get(0).value("subtitle").toString(), QStringLiteral("pics"));
        QCOMPARE(shelf.get(1).value("badge").toString(), QString::fromUtf8("已看完"));
        QFile::remove(b);
    }

    // 最近播放 removal from the page: one, several, all, each undone; the video files stay
    void recentShelfRemove()
    {
        QTemporaryDir state;
        QVERIFY(state.isValid());
        QStringList videos;
        {
            mitemite::ProgressStore store(state.path());
            for (int i = 0; i < 4; ++i) {
                videos << m_tmp.filePath(QStringLiteral("pics/r%1.mkv").arg(i));
                QVERIFY(touch(videos.last(), "video"));
                store.update(videos.last(), 10 + i, 100);
                QTest::qWait(5);
            }
        }
        mitemite::RecentShelf shelf(nullptr, state.path());
        QSignalSpy counted(&shelf, &mitemite::RecentShelf::countChanged);
        QCOMPARE(shelf.rowCount(), 4);
        QCOMPARE(shelf.get(0).value("path").toString(), videos[3]);

        const QVariantList one = shelf.remove({1}); // r2
        QCOMPARE(one.size(), 1);
        QCOMPARE(shelf.rowCount(), 3);
        QVERIFY(counted.count() > 0);
        const QVariantList two = shelf.remove({0, 2}); // r3, r0
        QCOMPARE(two.size(), 2);
        QCOMPARE(shelf.rowCount(), 1);
        QCOMPARE(shelf.get(0).value("path").toString(), videos[1]);
        shelf.restore(two);
        shelf.restore(one);
        QCOMPARE(shelf.rowCount(), 4);
        for (int i = 0; i < 4; ++i)
            QCOMPARE(shelf.get(i).value("path").toString(), videos[3 - i]); // back in the old order

        const QVariantList all = shelf.clear();
        QCOMPARE(all.size(), 4);
        QCOMPARE(shelf.rowCount(), 0);
        QCOMPARE(mitemite::ProgressStore(state.path()).get(videos[2]).position, 12.0); // resume kept
        shelf.restore(all);
        QCOMPARE(shelf.rowCount(), 4);
        for (const QString &v : videos) {
            QFile f(v);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), QByteArray("video"));
            f.close();
            QFile::remove(v);
        }
    }

    void recordHistorySetting()
    {
        mitemite::StartOptions o;
        o.shooting = true; // a scratch settings file
        {
            mitemite::MiteMiteApp app(o);
            QVERIFY(app.recordHistory()); // on by default
            QSignalSpy changed(&app, &mitemite::MiteMiteApp::settingsChanged);
            app.setRecordHistory(false);
            app.setRecordHistory(false);
            QCOMPARE(changed.count(), 1);
            QVERIFY(!app.recordHistory());
        }
        const QSettings ini(QDir::temp().filePath(QStringLiteral("hx-mitemite-shooter.ini")), QSettings::IniFormat);
        QCOMPARE(ini.value(QStringLiteral("privacy/recordHistory")).toBool(), false); // written to the settings file
    }

    // 长按倍速 snaps to a gear; 倍速沿用 is off until turned on
    void speedSettings()
    {
        mitemite::StartOptions o;
        o.shooting = true; // a scratch settings file
        QSettings(QDir::temp().filePath(QStringLiteral("hx-mitemite-shooter.ini")), QSettings::IniFormat).remove(QStringLiteral("player"));
        {
            mitemite::MiteMiteApp app(o);
            QCOMPARE(app.holdSpeed(), 2.0);
            QVERIFY(!app.keepSpeed());
            app.setHoldSpeed(2.8);
            QCOMPARE(app.holdSpeed(), 3.0);
            app.setKeepSpeed(true);
            QVERIFY(app.keepSpeed());
        }
        // the shooter clears its scratch file on start, so read what was written from the file itself
        const QSettings ini(QDir::temp().filePath(QStringLiteral("hx-mitemite-shooter.ini")), QSettings::IniFormat);
        QCOMPARE(ini.value(QStringLiteral("player/holdSpeed")).toDouble(), 3.0);
        QCOMPARE(ini.value(QStringLiteral("player/keepSpeed")).toBool(), true);
    }

    // 字幕: size and position kept in range and rounded as the player steps them; 按番剧记住 on by default
    void subtitleSettings()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        QCOMPARE(app.subtitleScale(), 1.0);
        QCOMPARE(app.subtitleOffset(), 0);
        QVERIFY(app.rememberSeries());
        QSignalSpy changed(&app, &mitemite::MiteMiteApp::settingsChanged);
        app.setSubtitleScale(1.0 + 0.1 + 0.1); // floating steps land on 1.2
        QCOMPARE(app.subtitleScale(), 1.2);
        app.setSubtitleScale(9);
        QCOMPARE(app.subtitleScale(), 3.0);
        app.setSubtitleScale(3.0);
        app.setSubtitleOffset(-99);
        QCOMPARE(app.subtitleOffset(), -10);
        app.setRememberSeries(false);
        QVERIFY(!app.rememberSeries());
        QCOMPARE(changed.count(), 4);
    }

    void videoKindAndEnhance()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        QCOMPARE(app.videoKind(QStringLiteral("/data/library/视频/001-番/Show [01].mkv")), QStringLiteral("anime"));
        QCOMPARE(app.videoKind(QStringLiteral("/media/Anime/Show/S01E01.mkv")), QStringLiteral("anime"));
        QCOMPARE(app.videoKind(QStringLiteral("/home/u/新番/x.mkv")), QStringLiteral("anime"));
        QCOMPARE(app.videoKind(QStringLiteral("/home/u/Videos/番茄炒蛋.mp4")), QStringLiteral("video"));
        QCOMPARE(app.videoKind(QStringLiteral("/home/u/Videos/review.mp4")), QStringLiteral("video"));
        const QString anime = QStringLiteral("anime"), video = QStringLiteral("video");
        QCOMPARE(app.effectFor(anime, QStringLiteral("enhance")), QStringLiteral("anime"));
        QCOMPARE(app.effectFor(video, QStringLiteral("enhance")), QStringLiteral("live"));
        app.setEffectFor(video, QStringLiteral("enhance"), QStringLiteral("off"));
        QCOMPARE(app.effectFor(video, QStringLiteral("enhance")), QStringLiteral("off"));
        QCOMPARE(app.effectFor(anime, QStringLiteral("enhance")), QStringLiteral("anime"));
        app.setEffectFor(anime, QStringLiteral("audioFx"), QStringLiteral("surround"));
        app.setEffectFor(video, QStringLiteral("audioFx"), QStringLiteral("off"));
        QCOMPARE(app.effectFor(anime, QStringLiteral("audioFx")), QStringLiteral("surround"));
        QCOMPARE(app.effectFor(video, QStringLiteral("audioFx")), QStringLiteral("off"));
    }

    // The settings page and the player bar write the same keys: a switch turns an effect back on to what it was
    void effectSwitchesRemember()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        const QString kind = QStringLiteral("anime"), interp = QStringLiteral("interpolation");
        QSignalSpy changed(&app, &mitemite::MiteMiteApp::effectChanged);
        QCOMPARE(app.effectFor(kind, interp), QStringLiteral("off"));
        QCOMPARE(app.effectLastOn(kind, interp), QStringLiteral("x2"));
        app.setEffectFor(kind, interp, QStringLiteral("display"));
        app.setEffectFor(kind, interp, QStringLiteral("off"));
        QCOMPARE(app.effectFor(kind, interp), QStringLiteral("off"));
        QCOMPARE(app.effectLastOn(kind, interp), QStringLiteral("display"));
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed.at(0).at(1).toString(), interp);
        app.setEffectFor(kind, interp, QStringLiteral("x9")); // not a value: ignored
        app.setEffectFor(kind, QStringLiteral("nope"), QStringLiteral("off"));
        QCOMPARE(changed.count(), 2);
        QCOMPARE(app.effectFor(kind, interp), QStringLiteral("off"));
        QCOMPARE(app.effectLastOn(QStringLiteral("video"), QStringLiteral("audioFx")), QStringLiteral("live"));

        QCOMPARE(app.hwdec(), QStringLiteral("auto-safe"));
        app.setHwdec(QStringLiteral("no"));
        QCOMPARE(app.hwdec(), QStringLiteral("no"));
        app.setHwdec(QStringLiteral("vdpau-maybe"));
        QCOMPARE(app.hwdec(), QStringLiteral("no"));
    }

    void trashAndRestore()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        const QString file = m_tmp.filePath("pics/gone.png");
        QVERIFY(touch(file));
        const QVariantMap r = app.trash(file);
        if (!r.value("ok").toBool() && QFile::remove(file))
            QSKIP(qPrintable("no trash here: " + r.value("error").toString()));
        QVERIFY(!QFile::exists(file));
        QVERIFY(app.restore(r.value("token").toInt()));
        QVERIFY(QFile::exists(file));
        QVERIFY(!app.restore(r.value("token").toInt())); // once only
        QFile::remove(file);
    }

    // 播放完毕 and 再次打开 are remembered; a launch that never opened a folder is the first run (welcome page)
    void playerChoicesPersist()
    {
        mitemite::StartOptions o;
        o.shooting = true; // a scratch settings file
        {
            mitemite::MiteMiteApp app(o);
            QVERIFY(app.autoNext());
            QVERIFY(!app.reopenFromStart());
            QVERIFY(app.firstRun());
            QSignalSpy changed(&app, &mitemite::MiteMiteApp::settingsChanged);
            app.setAutoNext(false);
            app.setAutoNext(false);
            app.setReopenFromStart(true);
            QCOMPARE(changed.count(), 2);
            app.rememberFolder(m_tmp.filePath("pics"));
            QVERIFY(!app.firstRun());
        }
        const QSettings ini(QDir::temp().filePath(QStringLiteral("hx-mitemite-shooter.ini")), QSettings::IniFormat);
        QCOMPARE(ini.value(QStringLiteral("player/autoNext")).toBool(), false);
        QCOMPARE(ini.value(QStringLiteral("player/reopenFromStart")).toBool(), true);
    }

    // a video played before shows its length and how far it was watched; the grid makes room only then
    void gridShowsProgress()
    {
        mitemite::ProgressStore store; // $XDG_STATE_HOME/hx-mitemite, as the player saves
        store.forgetAll();
        mitemite::DirModel dir;
        QSignalSpy loaded(&dir, &mitemite::DirModel::loaded);
        dir.setFolder(m_tmp.filePath("pics"));
        QVERIFY(loaded.wait(5000));
        mitemite::MediaListModel media;
        media.setDirModel(&dir);
        const auto roles = media.roleNames();
        const int badge = roles.key("badge"), subtitle = roles.key("subtitle");
        QVERIFY(!media.hasProgress());
        QCOMPARE(media.data(media.index(2, 0), subtitle).toString(), QString());
        store.update(m_tmp.filePath("pics/clip.mkv"), 754, 1440);
        media.setActive(false);
        media.setActive(true); // back from the player
        QVERIFY(media.hasProgress());
        QCOMPARE(media.data(media.index(2, 0), badge).toString(), QStringLiteral("24:00"));
        QCOMPARE(media.data(media.index(2, 0), subtitle).toString(), QString::fromUtf8("看到 12:34"));
        QCOMPARE(media.data(media.index(0, 0), subtitle).toString(), QString()); // images have none
        store.update(m_tmp.filePath("pics/clip.mkv"), 1430, 1440); // same size as the save before
        media.setActive(false);
        media.setActive(true);
        QCOMPARE(media.data(media.index(2, 0), subtitle).toString(), QString::fromUtf8("已看完"));
        store.forgetAll();
    }

    void gridRoles()
    {
        mitemite::DirModel dir;
        QSignalSpy loaded(&dir, &mitemite::DirModel::loaded);
        dir.setFolder(m_tmp.filePath("pics"));
        QVERIFY(loaded.wait(5000));
        mitemite::MediaListModel media;
        media.setDirModel(&dir);
        QCOMPARE(media.rowCount(), 3);
        const auto roles = media.roleNames();
        const int source = roles.key("source"), title = roles.key("title"), badge = roles.key("badge");
        QCOMPARE(media.data(media.index(0, 0), title).toString(), QStringLiteral("a2.png")); // natural order
        QVERIFY(media.data(media.index(0, 0), source).toString().startsWith(QStringLiteral("image://mitemite/thumb/")));
        QCOMPARE(media.data(media.index(2, 0), badge).toString(), QStringLiteral("视频"));
        QVERIFY(roles.values().contains("path")); // DirModel's own roles stay
    }

    void foldersInTheGrid()
    {
        QDir().mkpath(m_tmp.filePath("pics/sub"));
        mitemite::DirModel dir;
        dir.setShowDirs(true);
        QSignalSpy loaded(&dir, &mitemite::DirModel::loaded);
        dir.setFolder(m_tmp.filePath("pics"));
        QVERIFY(loaded.wait(5000));
        mitemite::MediaListModel grid;
        grid.setDirModel(&dir);
        const int title = grid.roleNames().key("title"), badge = grid.roleNames().key("badge");
        QCOMPARE(grid.rowCount(), 4); // the folder first
        QCOMPARE(grid.data(grid.index(0, 0), title).toString(), QStringLiteral("sub"));
        QCOMPARE(grid.data(grid.index(0, 0), badge).toString(), QStringLiteral("文件夹"));
        // the filmstrip leaves folders out and is addressed by path
        mitemite::MediaListModel strip;
        strip.setDirModel(&dir);
        strip.setFilesOnly(true);
        QCOMPARE(strip.rowCount(), 3);
        QCOMPARE(strip.pathAt(0), m_tmp.filePath("pics/a2.png"));
        QCOMPARE(strip.rowOfPath(m_tmp.filePath("pics/clip.mkv")), 2);
        QCOMPARE(strip.rowOfPath(m_tmp.filePath("pics/sub")), -1);
        QDir(m_tmp.filePath("pics/sub")).removeRecursively();
    }

    void parentDir()
    {
        mitemite::StartOptions o;
        o.shooting = true;
        mitemite::MiteMiteApp app(o);
        QCOMPARE(app.parentDir(m_tmp.filePath("pics")), QDir(m_tmp.path()).absolutePath());
        QCOMPARE(app.parentDir(QStringLiteral("/")), QString());
    }

    void singleInstanceHandsOff()
    {
        const QString sock = m_tmp.filePath("mitemite.sock");
        mitemite::SingleInstance first(sock), second(sock);
        QVERIFY(!second.handOff(QStringLiteral("/x"), {})); // nobody running yet
        QVERIFY(first.listen());
        QVERIFY(!second.listen());
        QSignalSpy got(&first, &mitemite::SingleInstance::received);
        bool ok = false;
        // handOff blocks for the reply, so it runs beside this thread's event loop
        std::thread t([&] { ok = second.handOff(QStringLiteral("/pics/a\tb.png"), QStringLiteral("tok")); });
        QVERIFY(got.wait(5000));
        t.join();
        QVERIFY(ok);
        QCOMPARE(got.at(0).at(0).toString(), QStringLiteral("/pics/a\tb.png"));
        QCOMPARE(got.at(0).at(1).toString(), QStringLiteral("tok"));
        first.close(); // gone: the launch opens its own window
        QVERIFY(!mitemite::SingleInstance::handOff(sock, QStringLiteral("/x"), {}));
    }

    void shelfLabels()
    {
        const QString root = m_tmp.filePath("anime");
        QDir().mkpath(root + "/Show A");
        QDir().mkpath(root + "/empty");
        for (const char *n : {"Show A - 01.mkv", "Show A - 02.mkv", "Show A - 03.mkv"})
            QVERIFY(touch(root + "/Show A/" + n, "\x1a\x45\xdf\xa3")); // a Matroska header: episodes must look playable
        mitemite::AnimeShelf shelf;
        shelf.setRoot(root);
        QCOMPARE(shelf.rowCount(), 1); // folders without episodes are not shows
        QVariantMap s = shelf.get(0);
        QCOMPARE(s.value("title").toString(), QStringLiteral("Show A"));
        QCOMPARE(s.value("episodes").toInt(), 3);
        QCOMPARE(s.value("subtitle").toString(), QString::fromUtf8("从 第 1 集 开始"));
        mitemite::AnimeLibrary lib;
        lib.setFolder(root + "/Show A");
        lib.saveProgress(root + "/Show A/Show A - 01.mkv", 1400, 1440); // finished
        lib.saveProgress(root + "/Show A/Show A - 02.mkv", 300, 1440);
        shelf.refresh();
        s = shelf.get(0);
        QCOMPARE(s.value("subtitle").toString(), QString::fromUtf8("继续看 第 2 集"));
        QVERIFY(s.value("continuePath").toString().endsWith(QStringLiteral("02.mkv")));
    }
};

QTEST_MAIN(TstUi)
#include "tst_ui.moc"
