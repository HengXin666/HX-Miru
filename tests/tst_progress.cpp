// ProgressStore: progress.json survives broken files, newer builds and an upgrade, downgrade, upgrade round trip
#include "ProgressStore.h"
#include "testutil.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::ProgressStore;

class TstProgress : public QObject
{
    Q_OBJECT

private:
    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    static QJsonObject json(const QString &path) { return QJsonDocument::fromJson(read(path)).object(); }
    static QStringList siblings(const QString &dir, const QString &pattern)
    {
        return QDir(dir).entryList({pattern}, QDir::Files);
    }

private slots:
    void keepsProgress()
    {
        QTemporaryDir tmp;
        {
            ProgressStore s(tmp.path());
            s.update(QStringLiteral("/v/ep01.mkv"), 300, 1440);
        }
        ProgressStore s(tmp.path());
        QCOMPARE(s.get(QStringLiteral("/v/ep01.mkv")).position, 300.0);
        QCOMPARE(json(s.filePath()).value("version").toInt(), 2);
    }

    // 已看完 is not forever: rewatching (well back from the end) saves a resume position again
    void rewatchClearsFinished()
    {
        QTemporaryDir tmp;
        ProgressStore s(tmp.path());
        const QString ep = QStringLiteral("/v/ep01.mkv");
        s.update(ep, 1430, 1440);
        QVERIFY(s.get(ep).finished);
        s.update(ep, 2, 1440); // reopened from the start: a stray early save keeps the mark
        QVERIFY(s.get(ep).finished);
        s.update(ep, 300, 1440);
        QVERIFY(!s.get(ep).finished);
        QCOMPARE(s.get(ep).position, 300.0);
        s.update(ep, 1330, 1440); // near the end again: finished again
        QVERIFY(s.get(ep).finished);
    }

    // The player saves the end as the duration on eof-reached: a short clip whose last periodic save was well before
    // the end (9.84 of 12: below 92% and outside the 10% tail) is finished, and opens from the start
    void savedAtTheEndIsFinished()
    {
        QTemporaryDir tmp;
        ProgressStore s(tmp.path());
        const QString clip = QStringLiteral("/v/clip.mkv");
        s.update(clip, 9.84, 12.021);
        QVERIFY(!s.get(clip).finished);
        s.update(clip, 12.021, 12.021);
        QVERIFY(s.get(clip).finished);
        s.update(clip, 0.4, 12.021); // opened again: an early save keeps the mark
        QVERIFY(s.get(clip).finished);
    }

    // The broken file is moved aside before anything is written, so the next save cannot wipe it
    void brokenFileKept()
    {
        QTemporaryDir tmp;
        const QString file = tmp.filePath(QStringLiteral("progress.json"));
        const QByteArray broken = R"({"version":1,"files":{"/v/ep01.mkv":{"position":3)";
        QVERIFY(testutil::touch(file, broken));
        ProgressStore s(tmp.path());
        QVERIFY(!s.readOnly());
        QVERIFY(s.recent(-1).isEmpty());
        s.update(QStringLiteral("/v/ep02.mkv"), 10, 1440);
        const QStringList kept = siblings(tmp.path(), QStringLiteral("progress.json.corrupt-*"));
        QCOMPARE(kept.size(), 1);
        QCOMPARE(read(tmp.filePath(kept.first())), broken);
        QCOMPARE(ProgressStore(tmp.path()).get(QStringLiteral("/v/ep02.mkv")).position, 10.0);
    }

    // A newer schema is shown but never written
    void newerFileReadOnly()
    {
        QTemporaryDir tmp;
        const QString file = tmp.filePath(QStringLiteral("progress.json"));
        const QByteArray newer =
            R"({"version":3,"files":{"/v/ep01.mkv":{"position":600,"duration":1440,"watched":"2027-01-01T00:00:00Z"}}})";
        QVERIFY(testutil::touch(file, newer));
        ProgressStore s(tmp.path());
        QVERIFY(s.readOnly());
        QCOMPARE(s.get(QStringLiteral("/v/ep01.mkv")).position, 600.0);
        s.update(QStringLiteral("/v/ep01.mkv"), 700, 1440);
        s.forget(QStringLiteral("/v/ep01.mkv"));
        QCOMPARE(read(file), newer);
    }

    // upgrade: a newer build adds keys within schema 2; downgrade: this build saves; upgrade: the keys are there
    void roundTripKeepsNewerKeys()
    {
        QTemporaryDir tmp;
        const QString file = tmp.filePath(QStringLiteral("progress.json"));
        QVERIFY(testutil::touch(file, R"({"version":2,"lastOpened":"/v","files":{
            "/v/ep01.mkv":{"position":600,"duration":1440,"finished":false,"updated":"2027-01-01T00:00:00Z",
                           "audio":"jpn","watched":"2027-01-01T00:00:00Z"},
            "/v/ep02.mkv":{"position":5,"duration":1440,"finished":false,"updated":"2027-01-01T00:00:00Z"}}})"));
        {
            ProgressStore s(tmp.path());
            s.update(QStringLiteral("/v/ep01.mkv"), 900, 1440);
            s.forget(QStringLiteral("/v/ep02.mkv"));
        }
        const QJsonObject root = json(file);
        QCOMPARE(root.value("version").toInt(), 2);
        QCOMPARE(root.value("lastOpened").toString(), QStringLiteral("/v"));
        const QJsonObject ep01 = root.value("files").toObject().value("/v/ep01.mkv").toObject();
        QCOMPARE(ep01.value("position").toDouble(), 900.0);
        QCOMPARE(ep01.value("audio").toString(), QStringLiteral("jpn"));
        QVERIFY(!root.value("files").toObject().contains("/v/ep02.mkv"));
    }

    // A file from before the version key reads as schema 0: kept as .pre-v2 on the first save
    void unversionedFileMigrated()
    {
        QTemporaryDir tmp;
        const QString file = tmp.filePath(QStringLiteral("progress.json"));
        const QByteArray old = R"({"files":{"/v/ep01.mkv":{"position":42,"duration":1440}}})";
        QVERIFY(testutil::touch(file, old));
        ProgressStore s(tmp.path());
        QCOMPARE(s.get(QStringLiteral("/v/ep01.mkv")).position, 42.0);
        s.update(QStringLiteral("/v/ep02.mkv"), 1, 1440);
        QCOMPARE(read(file + QStringLiteral(".pre-v2")), old);
        QCOMPARE(ProgressStore(tmp.path()).get(QStringLiteral("/v/ep01.mkv")).position, 42.0);
    }
};

QTEST_GUILESS_MAIN(TstProgress)
#include "tst_progress.moc"
