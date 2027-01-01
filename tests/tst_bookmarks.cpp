// BookmarkStore / Bookmarks: per-file bookmarks in bookmarks.json, sorted, no near duplicates, kept across restarts
// and between two writers, a newer build's file left alone
#include "BookmarkStore.h"
#include "testutil.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::BookmarkStore;
using mitemite::Bookmarks;

class TstBookmarks : public QObject
{
    Q_OBJECT

private:
    static QList<double> times(const QList<mitemite::Bookmark> &marks)
    {
        QList<double> out;
        for (const auto &b : marks)
            out.append(b.time);
        return out;
    }
    const QString ep1 = QStringLiteral("/v/ep01.mkv");
    const QString ep2 = QStringLiteral("/v/ep02.mkv");

private slots:
    void addSortedAndKept()
    {
        QTemporaryDir tmp;
        {
            BookmarkStore s(tmp.path());
            QVERIFY(s.add(ep1, 600, QStringLiteral("  ED 前彩蛋 ")));
            QVERIFY(s.add(ep1, 192.5));
            QVERIFY(s.add(ep1, 300, QStringLiteral("名场面")));
        }
        BookmarkStore s(tmp.path());
        const auto marks = s.list(ep1);
        QCOMPARE(times(marks), (QList<double>{192.5, 300, 600}));
        QCOMPARE(marks[0].note, QString());
        QCOMPARE(marks[2].note, QStringLiteral("ED 前彩蛋")); // trimmed
        QVERIFY(marks[0].created.isValid());
        QVERIFY(s.list(ep2).isEmpty()); // per file
    }

    void nearDuplicateRefused()
    {
        QTemporaryDir tmp;
        BookmarkStore s(tmp.path());
        QVERIFY(s.add(ep1, 100));
        QVERIFY(!s.add(ep1, 100.6));
        QVERIFY(!s.add(ep1, 99.2));
        QVERIFY(s.add(ep1, 101.5));
        QVERIFY(s.add(ep2, 100)); // another file is another list
        QCOMPARE(times(s.list(ep1)), (QList<double>{100, 101.5}));
    }

    void removeAndNote()
    {
        QTemporaryDir tmp;
        BookmarkStore s(tmp.path());
        s.add(ep1, 10);
        s.add(ep1, 20);
        QVERIFY(s.setNote(ep1, 20, QStringLiteral("截图这帧")));
        QVERIFY(!s.setNote(ep1, 30, QStringLiteral("x")));
        QVERIFY(s.remove(ep1, 10));
        QVERIFY(!s.remove(ep1, 10));
        const auto marks = BookmarkStore(tmp.path()).list(ep1);
        QCOMPARE(marks.size(), 1);
        QCOMPARE(marks[0].note, QStringLiteral("截图这帧"));
        // the last one gone: the file drops the entry
        QVERIFY(s.remove(ep1, 20));
        QFile f(s.filePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(o.value("version").toInt(), 1);
        QVERIFY(o.value("files").toObject().isEmpty());
    }

    // two stores (two windows) writing in turn keep each other's bookmarks
    void twoWriters()
    {
        QTemporaryDir tmp;
        BookmarkStore a(tmp.path()), b(tmp.path());
        QVERIFY(a.add(ep1, 10));
        QVERIFY(b.add(ep1, 20));
        QVERIFY(a.add(ep2, 5));
        QCOMPARE(times(b.list(ep1)), (QList<double>{10, 20}));
        QCOMPARE(times(a.list(ep2)), (QList<double>{5}));
    }

    void relativePathIsTheSameFile()
    {
        QTemporaryDir tmp;
        BookmarkStore s(tmp.path());
        QVERIFY(QDir::setCurrent(tmp.path()));
        QVERIFY(s.add(QStringLiteral("clip.mkv"), 3));
        QCOMPARE(s.list(tmp.filePath(QStringLiteral("clip.mkv"))).size(), 1);
    }

    void newerFileReadOnly()
    {
        QTemporaryDir tmp;
        const QByteArray newer = R"({"version":9,"files":{"/v/ep01.mkv":[{"time":42}]}})";
        QVERIFY(testutil::touch(tmp.filePath(QStringLiteral("bookmarks.json")), newer));
        BookmarkStore s(tmp.path());
        QCOMPARE(times(s.list(ep1)), (QList<double>{42}));
        QVERIFY(s.readOnly());
        QVERIFY(!s.add(ep1, 100));
        QFile f(s.filePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), newer);
    }

    void qmlObjectFollowsPath()
    {
        QTemporaryDir tmp;
        Bookmarks m(nullptr, tmp.path());
        QSignalSpy changed(&m, &Bookmarks::listChanged);
        QVERIFY(!m.add(5)); // no file yet
        m.setPath(ep1);
        QVERIFY(m.add(30, QStringLiteral("OP")));
        QVERIFY(m.add(12));
        QCOMPARE(m.list().size(), 2);
        QCOMPARE(m.list()[0].toMap().value("time").toDouble(), 12.0);
        QCOMPARE(m.list()[1].toMap().value("note").toString(), QStringLiteral("OP"));
        QVERIFY(m.setNote(12, QStringLiteral("回想")));
        QVERIFY(m.remove(30));
        m.setPath(ep2);
        QVERIFY(m.list().isEmpty());
        m.setPath(ep1);
        QCOMPARE(m.list().size(), 1);
        QCOMPARE(m.list()[0].toMap().value("note").toString(), QStringLiteral("回想"));
        QVERIFY(changed.size() >= 6);
    }
};

QTEST_GUILESS_MAIN(TstBookmarks)
#include "tst_bookmarks.moc"
