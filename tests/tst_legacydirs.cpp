// The HX-Miru config and state directories move into the HX-MiteMite ones, conflicts kept as .old
#include "LegacyDirs.h"
#include "MpvConfig.h"
#include "testutil.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace mitemite;

class TstLegacyDirs : public QObject
{
    Q_OBJECT

private:
    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void renamesWhenNewIsMissing()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        QVERIFY(d.mkpath("old/sub"));
        QVERIFY(testutil::touch(d.filePath("old/sub/a"), "a"));
        QCOMPARE(mergeDirInto(d.filePath("old"), d.filePath("x/new")), 1);
        QCOMPARE(read(d.filePath("x/new/sub/a")), QByteArray("a"));
        QVERIFY(!d.exists("old"));
        QCOMPARE(mergeDirInto(d.filePath("old"), d.filePath("x/new")), 0); // idempotent
    }

    void mergesAndKeepsConflictsAsOld()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        QVERIFY(d.mkpath("old") && d.mkpath("new"));
        QVERIFY(testutil::touch(d.filePath("old/progress.json"), "old"));
        QVERIFY(testutil::touch(d.filePath("old/.hidden"), "h"));
        QVERIFY(testutil::touch(d.filePath("new/progress.json"), "new"));
        QVERIFY(testutil::touch(d.filePath("new/progress.json.old"), "older"));
        QCOMPARE(mergeDirInto(d.filePath("old"), d.filePath("new")), 2);
        QCOMPARE(read(d.filePath("new/progress.json")), QByteArray("new"));
        QCOMPARE(read(d.filePath("new/progress.json.old")), QByteArray("older"));
        QCOMPARE(read(d.filePath("new/progress.json.old.1")), QByteArray("old"));
        QCOMPARE(read(d.filePath("new/.hidden")), QByteArray("h"));
        QVERIFY(!d.exists("old"));
    }

    void migratesXdgDirsAndIni()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(d.filePath("config")));
        qputenv("XDG_STATE_HOME", QFile::encodeName(d.filePath("state")));
        QVERIFY(d.mkpath("config/hx-miru") && d.mkpath("state/hx-miru/watch_later"));
        QVERIFY(testutil::touch(d.filePath("config/hx-miru/hx-miru.ini"), "[General]\ntheme=dark\n"));
        QVERIFY(testutil::touch(d.filePath("config/hx-miru/default-apps.before"), "image/png=\n"));
        QVERIFY(testutil::touch(d.filePath("state/hx-miru/progress.json"), "{}"));

        migrateLegacyDirs();
        QCOMPARE(mitemiteConfigDir(), d.filePath("config/hx-mitemite"));
        QCOMPARE(read(d.filePath("config/hx-mitemite/hx-mitemite.ini")), QByteArray("[General]\ntheme=dark\n"));
        QVERIFY(QFile::exists(d.filePath("config/hx-mitemite/default-apps.before")));
        QVERIFY(QFile::exists(d.filePath("state/hx-mitemite/progress.json")));
        QVERIFY(QFileInfo(d.filePath("state/hx-mitemite/watch_later")).isDir());
        QVERIFY(!d.exists("config/hx-miru") && !d.exists("state/hx-miru"));

        // a second run with a fresh legacy ini keeps the current settings
        QVERIFY(d.mkpath("config/hx-miru"));
        QVERIFY(testutil::touch(d.filePath("config/hx-miru/hx-miru.ini"), "stale"));
        migrateLegacyDirs();
        QCOMPARE(read(d.filePath("config/hx-mitemite/hx-mitemite.ini")), QByteArray("[General]\ntheme=dark\n"));
        QCOMPARE(read(d.filePath("config/hx-mitemite/hx-mitemite.ini.old")), QByteArray("stale"));
        migrateLegacyDirs(); // nothing left to move
        QCOMPARE(read(d.filePath("config/hx-mitemite/hx-mitemite.ini")), QByteArray("[General]\ntheme=dark\n"));
    }
};

QTEST_GUILESS_MAIN(TstLegacyDirs)
#include "tst_legacydirs.moc"
