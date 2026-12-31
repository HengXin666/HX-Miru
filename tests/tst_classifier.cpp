// Classifier: dry-run plan, apply with journal, undo, collisions, hidden and in-target files
#include "Classifier.h"
#include "testutil.h"

#include <QTemporaryDir>
#include <QtTest>

using mitemite::Classifier;

class TstClassifier : public QObject
{
    Q_OBJECT

private:
    static QString rel(const QString &dir, const QString &path) { return QDir(dir).relativeFilePath(path); }

    static void fill(const QDir &d)
    {
        for (const char *n : {"a.jpg", "b.png", "ep01.mkv", "ep02.mp4", "readme.txt", ".secret.jpg"})
            QVERIFY(testutil::touch(d.filePath(n), n));
    }

private slots:
    void planIsDryRun()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        Classifier c;
        const auto ops = c.plan(tmp.path());
        QCOMPARE(ops.size(), 4);
        QStringList targets;
        for (const auto &op : ops)
            targets << rel(tmp.path(), op.to);
        targets.sort();
        QCOMPARE(targets, (QStringList{QStringLiteral("图片/a.jpg"), QStringLiteral("图片/b.png"),
                                       QStringLiteral("视频/ep01.mkv"), QStringLiteral("视频/ep02.mp4")}));
        QVERIFY(QFile::exists(d.filePath("a.jpg")));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("图片"))));
        QCOMPARE(c.planFor(tmp.path()).size(), 4);
    }

    void applyAndUndo()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        Classifier c;
        QString error;
        QCOMPARE(c.apply(tmp.path(), c.plan(tmp.path()), &error), 4);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("图片/a.jpg"))));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("视频/ep02.mp4"))));
        QVERIFY(QFile::exists(d.filePath("readme.txt")));
        QVERIFY(QFile::exists(d.filePath(".secret.jpg")));
        QVERIFY(c.canUndo(tmp.path()));
        QVERIFY(c.plan(tmp.path()).isEmpty()); // already in target folders

        QCOMPARE(c.undo(tmp.path(), &error), 4);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(d.filePath("a.jpg")));
        QVERIFY(QFile::exists(d.filePath("ep01.mkv")));
        QVERIFY(!QFile::exists(d.filePath(QStringLiteral("图片"))));
        QVERIFY(!c.canUndo(tmp.path()));
    }

    void undoesLegacyJournal()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        Classifier c;
        QCOMPARE(c.apply(tmp.path(), c.plan(tmp.path())), 4);
        QVERIFY(QFile::rename(d.filePath(Classifier::kJournalName), d.filePath(Classifier::kLegacyJournalName)));
        QVERIFY(c.canUndo(tmp.path()));
        QCOMPARE(c.undo(tmp.path()), 4);
        QVERIFY(QFile::exists(d.filePath("a.jpg")));
        QVERIFY(!QFile::exists(d.filePath(Classifier::kLegacyJournalName)));
        QVERIFY(!c.canUndo(tmp.path()));
    }

    void neverOverwrites()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        QVERIFY(d.mkdir(QStringLiteral("图片")));
        QVERIFY(testutil::touch(d.filePath(QStringLiteral("图片/a.jpg")), "old"));
        QVERIFY(testutil::touch(d.filePath(QStringLiteral("图片/a-1.jpg")), "old1"));
        QVERIFY(testutil::touch(d.filePath("a.jpg"), "new"));
        Classifier c;
        const auto ops = c.plan(tmp.path());
        QCOMPARE(ops.size(), 1);
        QCOMPARE(rel(tmp.path(), ops.first().to), QStringLiteral("图片/a-2.jpg"));
        QCOMPARE(c.apply(tmp.path(), ops), 1);
        QFile old(d.filePath(QStringLiteral("图片/a.jpg")));
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("old"));
        // Undo keeps the pre-existing folder since it was not created by apply
        QCOMPARE(c.undo(tmp.path()), 1);
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("图片/a.jpg"))));
        QVERIFY(QFile::exists(d.filePath("a.jpg")));
    }

    void freeNameCountsTaken()
    {
        QTemporaryDir tmp;
        QCOMPARE(Classifier::freeName(tmp.path(), "x.png", {"x.png"}), QStringLiteral("x-1.png"));
        QCOMPARE(Classifier::freeName(tmp.path(), "noext", {"noext", "noext-1"}), QStringLiteral("noext-2"));
    }

    void customFolderNames()
    {
        QTemporaryDir tmp;
        fill(QDir(tmp.path()));
        Classifier c;
        c.setImageFolder("Pictures");
        c.setVideoFolder("Videos");
        QCOMPARE(c.applyPlan(tmp.path()), 4);
        QVERIFY(QFile::exists(QDir(tmp.path()).filePath("Pictures/b.png")));
        QVERIFY(QFile::exists(QDir(tmp.path()).filePath("Videos/ep01.mkv")));
    }

    void undoSkipsMovedAway()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        Classifier c;
        QCOMPARE(c.apply(tmp.path(), c.plan(tmp.path())), 4);
        QVERIFY(QFile::remove(d.filePath(QStringLiteral("图片/a.jpg"))));
        QString error;
        QCOMPARE(c.undo(tmp.path(), &error), 3);
        QVERIFY(!error.isEmpty());
    }

    // A journal that does not parse is kept as .corrupt-<time>, not deleted; nothing moves
    void corruptJournalKept()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        Classifier c;
        QCOMPARE(c.apply(tmp.path(), c.plan(tmp.path())), 4);
        QVERIFY(testutil::touch(d.filePath(Classifier::kJournalName), "{\"version\": 1, \"moves\": ["));
        QString error;
        QCOMPARE(c.undo(tmp.path(), &error), 0);
        QVERIFY(error.contains(QStringLiteral("unreadable")));
        const QStringList kept = d.entryList({QString::fromLatin1(Classifier::kJournalName) + ".corrupt-*"},
                                             QDir::Files | QDir::Hidden);
        QCOMPARE(kept.size(), 1);
        QFile f(d.filePath(kept.first()));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("{\"version\": 1, \"moves\": ["));
        QVERIFY(QFile::exists(d.filePath(QStringLiteral("图片/a.jpg"))));
    }

    // A journal of a newer build is neither acted on, deleted nor replaced by the next apply
    void newerJournalUntouched()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        fill(d);
        const QByteArray newer = R"({"version": 2, "steps": [{"from": "x.jpg", "to": "图片/x.jpg"}]})";
        QVERIFY(testutil::touch(d.filePath(Classifier::kJournalName), newer));
        Classifier c;
        QString error;
        QCOMPARE(c.undo(tmp.path(), &error), 0);
        QVERIFY(error.contains(QStringLiteral("newer")));
        error.clear();
        QCOMPARE(c.apply(tmp.path(), c.plan(tmp.path()), &error), 0);
        QVERIFY(error.contains(QStringLiteral("newer")));
        QVERIFY(QFile::exists(d.filePath("a.jpg")));
        QFile f(d.filePath(Classifier::kJournalName));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), newer);
    }
};

QTEST_GUILESS_MAIN(TstClassifier)
#include "tst_classifier.moc"
