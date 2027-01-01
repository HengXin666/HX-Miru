// 最近播放 history: v1 files, 不记录历史, removing one or several entries, clearing, undo, a stale store not writing
// removed entries back, and 清空播放历史 with resume positions and thumbnails, never touching the videos
#include "ProgressStore.h"
#include "ThumbnailPaths.h"
#include "WatchHistory.h"
#include "testutil.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace mitemite;

class TestHistory : public QObject
{
    Q_OBJECT
    QTemporaryDir m_tmp;
    QString m_state;
    QString m_videos;

    QStringList recentPaths(const ProgressStore &s) const
    {
        QStringList out;
        for (const ProgressStore::Entry &e : s.recent(-1))
            out << e.path;
        return out;
    }
    QString video(const char *name) const { return m_videos + u'/' + QLatin1String(name); }
    // every file below the videos folder with its md5, so a test sees any file removed or changed
    QMap<QString, QByteArray> videoTree() const
    {
        QMap<QString, QByteArray> out;
        QDirIterator it(m_videos, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            if (f.open(QIODevice::ReadOnly))
                out.insert(f.fileName(), QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5));
        }
        return out;
    }
    void freshState()
    {
        QDir(m_state).removeRecursively();
        QVERIFY(QDir().mkpath(m_state));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_tmp.isValid());
        m_state = m_tmp.filePath("state");
        m_videos = m_tmp.filePath("videos");
        qputenv("XDG_CACHE_HOME", QFile::encodeName(m_tmp.filePath("cache")));
        QVERIFY(QDir().mkpath(m_videos));
        for (const char *n : {"a.mkv", "b.mkv", "c.mkv", "d.mkv"})
            QVERIFY(testutil::touch(video(n), QByteArray("video ") + n));
    }
    void init() { freshState(); }

    void v1FileKeepsItsHistory()
    {
        const QJsonObject files{
            {video("a.mkv"), QJsonObject{{"position", 30}, {"duration", 100}, {"updated", "2026-12-30T10:00:00Z"}}},
            {video("b.mkv"), QJsonObject{{"position", 60}, {"duration", 100}, {"updated", "2026-12-31T10:00:00Z"}}}};
        QFile f(m_state + "/progress.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{"version", 1}, {"files", files}}).toJson());
        f.close();
        ProgressStore s(m_state);
        QCOMPARE(recentPaths(s), QStringList({video("b.mkv"), video("a.mkv")}));
        // the first change writes v2; the history survives it
        s.removeFromHistory({video("a.mkv")});
        ProgressStore again(m_state);
        QCOMPARE(recentPaths(again), QStringList({video("b.mkv")}));
        QCOMPARE(again.get(video("a.mkv")).position, 30.0);
    }

    void removeOneKeepsResume()
    {
        ProgressStore s(m_state);
        s.update(video("a.mkv"), 10, 100);
        QTest::qWait(5);
        s.update(video("b.mkv"), 20, 100);
        QCOMPARE(recentPaths(s), QStringList({video("b.mkv"), video("a.mkv")}));
        const QList<HistoryMark> marks = s.removeFromHistory({video("b.mkv")});
        QCOMPARE(marks.size(), 1);
        QCOMPARE(recentPaths(s), QStringList({video("a.mkv")}));
        QCOMPARE(s.get(video("b.mkv")).position, 20.0); // still resumes where it was
        s.restoreHistory(marks);
        QCOMPARE(recentPaths(s), QStringList({video("b.mkv"), video("a.mkv")})); // back in its old place
    }

    void removeSeveralAndClear()
    {
        ProgressStore s(m_state);
        for (const char *n : {"a.mkv", "b.mkv", "c.mkv", "d.mkv"}) {
            s.update(video(n), 5, 100);
            QTest::qWait(5);
        }
        const QList<HistoryMark> some = s.removeFromHistory({video("a.mkv"), video("c.mkv"), video("missing.mkv")});
        QCOMPARE(some.size(), 2);
        QCOMPARE(recentPaths(s), QStringList({video("d.mkv"), video("b.mkv")}));
        QCOMPARE(s.removeFromHistory({video("a.mkv")}).size(), 0); // already out: nothing to undo twice
        const QList<HistoryMark> rest = s.clearHistory();
        QCOMPARE(rest.size(), 2);
        QVERIFY(s.recent(-1).isEmpty());
        QCOMPARE(ProgressStore(m_state).recent(-1).size(), 0); // saved
        s.restoreHistory(rest + some);
        QCOMPARE(recentPaths(s), QStringList({video("d.mkv"), video("c.mkv"), video("b.mkv"), video("a.mkv")}));
    }

    void notRecordingKeepsResumeOnly()
    {
        ProgressStore s(m_state);
        s.update(video("a.mkv"), 10, 100);
        s.update(video("b.mkv"), 42, 100, false);
        QCOMPARE(recentPaths(s), QStringList({video("a.mkv")}));
        QCOMPARE(s.get(video("b.mkv")).position, 42.0);
        const QDateTime before = s.recent(-1).first().progress.watched;
        QTest::qWait(5);
        s.update(video("a.mkv"), 50, 100, false); // watching an entry already listed does not move it either
        QCOMPARE(s.recent(-1).first().progress.watched, before);
        QCOMPARE(s.get(video("a.mkv")).position, 50.0);
    }

    void staleStoreDoesNotWriteBack()
    {
        ProgressStore player(m_state); // the player's copy, made before the removal
        player.update(video("a.mkv"), 10, 100);
        player.update(video("b.mkv"), 10, 100);
        ProgressStore page(m_state);
        page.removeFromHistory({video("a.mkv")});
        page.forget(video("b.mkv"));
        player.update(video("c.mkv"), 10, 100); // a periodic save from the player
        QCOMPARE(recentPaths(ProgressStore(m_state)), QStringList({video("c.mkv")}));
        QCOMPARE(player.get(video("b.mkv")).position, 0.0); // reads follow the file too
    }

    void clearHistoryOnly()
    {
        ProgressStore s(m_state);
        s.update(video("a.mkv"), 10, 100);
        QVERIFY(QDir().mkpath(m_state + "/watch_later"));
        QVERIFY(testutil::touch(m_state + "/watch_later/" + watchLaterName(video("a.mkv")), "start=10"));
        QVERIFY(thumbs::save(QImage(8, 8, QImage::Format_RGB32), video("a.mkv"), thumbs::Flavor::Large));
        const auto before = videoTree();
        const ClearResult r = clearWatchData({}, m_state);
        QCOMPARE(r.history.size(), 1);
        QCOMPARE(r.resume, 0);
        QVERIFY(ProgressStore(m_state).recent(-1).isEmpty());
        QCOMPARE(ProgressStore(m_state).get(video("a.mkv")).position, 10.0);
        QVERIFY(QFileInfo::exists(m_state + "/watch_later/" + watchLaterName(video("a.mkv"))));
        QVERIFY(QFileInfo::exists(thumbs::thumbnailPath(video("a.mkv"), thumbs::Flavor::Large)));
        QCOMPARE(videoTree(), before);
    }

    void clearEverythingButTheVideos()
    {
        ProgressStore s(m_state);
        s.update(video("a.mkv"), 10, 100);
        s.update(video("b.mkv"), 20, 100);
        s.update(video("d.mkv"), 30, 100, false); // not in the history, but its resume goes with the rest
        const QString wl = m_state + "/watch_later";
        QVERIFY(QDir().mkpath(wl));
        QVERIFY(testutil::touch(wl + u'/' + watchLaterName(video("a.mkv")), "start=10"));
        QVERIFY(testutil::touch(wl + "/redirect-entry", "# redirect"));
        // a link in watch_later pointing at a video: the link may go, the video must not
        QVERIFY(QFile::link(video("c.mkv"), wl + "/link.mkv"));
        for (auto f : {thumbs::Flavor::Normal, thumbs::Flavor::Large})
            QVERIFY(thumbs::save(QImage(8, 8, QImage::Format_RGB32), video("a.mkv"), f));
        QVERIFY(thumbs::save(QImage(8, 8, QImage::Format_RGB32), video("c.mkv"), thumbs::Flavor::Large)); // not in history
        const auto before = videoTree();
        QCOMPARE(before.size(), 4);

        const ClearResult r = clearWatchData({true, true}, m_state);
        QCOMPARE(r.history.size(), 2);
        QCOMPARE(r.resume, 3);
        QCOMPARE(r.watchLater, 2);
        QCOMPARE(r.thumbnails, 2);
        const ProgressStore after(m_state);
        QVERIFY(after.recent(-1).isEmpty());
        QCOMPARE(after.get(video("d.mkv")).position, 0.0);
        QVERIFY(!QFileInfo::exists(wl + u'/' + watchLaterName(video("a.mkv"))));
        QVERIFY(QFileInfo(wl).isDir());
        QVERIFY(!QFileInfo::exists(thumbs::thumbnailPath(video("a.mkv"), thumbs::Flavor::Large)));
        QVERIFY(QFileInfo::exists(thumbs::thumbnailPath(video("c.mkv"), thumbs::Flavor::Large)));
        QCOMPARE(videoTree(), before); // every video still there, byte for byte
        QFile::remove(wl + "/link.mkv");
    }

    void watchLaterNameIsMpvs()
    {
        // mpv names the file after the uppercase md5 of the path it loaded
        QCOMPARE(watchLaterName(QStringLiteral("/v/a.mkv")),
                 QString::fromLatin1(QCryptographicHash::hash("/v/a.mkv", QCryptographicHash::Md5).toHex().toUpper()));
        QCOMPARE(watchLaterName(QStringLiteral("/v/a.mkv")).size(), 32);
    }
};

QTEST_MAIN(TestHistory)
#include "tst_history.moc"
