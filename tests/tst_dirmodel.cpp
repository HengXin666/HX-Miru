// DirModel: listing, filters, roles, watcher-driven inserts and removals without reordering
#include "DirModel.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::DirModel;

class TstDirModel : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;

    QStringList names(const DirModel &m)
    {
        QStringList out;
        for (int i = 0; i < m.rowCount(); ++i)
            out << m.data(m.index(i), DirModel::NameRole).toString();
        return out;
    }

    void load(DirModel &m, const QString &dir)
    {
        QSignalSpy loaded(&m, &DirModel::loaded);
        m.setFolder(dir);
        QVERIFY(loaded.wait(5000));
    }

private slots:
    void initTestCase()
    {
        qputenv("LC_ALL", "en_US.UTF-8");
        QVERIFY(m_tmp.isValid());
        const QDir d(m_tmp.path());
        for (const char *n : {"img10.jpg", "img2.jpg", "IMG1.png", "clip.mkv", "notes.txt", ".hidden.png"})
            QVERIFY(testutil::touch(d.filePath(n)));
        QVERIFY(testutil::writeImage(d.filePath("noext"), 4, 4)); // PNG without suffix: content sniff
        QVERIFY(d.mkdir("sub"));
    }

    void listsMediaInOrder()
    {
        DirModel m;
        load(m, m_tmp.path());
        QCOMPARE(names(m), (QStringList{"clip.mkv", "IMG1.png", "img2.jpg", "img10.jpg", "noext"}));
        QCOMPARE(m.indexOfPath(QDir(m_tmp.path()).filePath("img2.jpg")), 2);
        QCOMPARE(m.indexOfPath("/nope"), -1);
        QVERIFY(m.data(m.index(0), DirModel::IsVideoRole).toBool());
        QVERIFY(m.data(m.index(1), DirModel::IsImageRole).toBool());
        QCOMPARE(m.data(m.index(2), DirModel::SizeRole).toLongLong(), 1);
        QVERIFY(m.data(m.index(2), DirModel::MtimeRole).toDateTime().isValid());
        QVERIFY(m.roleNames().values().contains("path"));
    }

    void filters()
    {
        DirModel m;
        load(m, m_tmp.path());
        m.setFilter(DirModel::Videos);
        QCOMPARE(names(m), QStringList{"clip.mkv"});
        m.setFilter(DirModel::Images);
        QCOMPARE(names(m), (QStringList{"IMG1.png", "img2.jpg", "img10.jpg", "noext"}));
        m.setFilter(DirModel::All);
        QCOMPARE(m.rowCount(), 5);
    }

    void showDirsPutsThemFirst()
    {
        DirModel m;
        m.setShowDirs(true);
        load(m, m_tmp.path());
        QCOMPARE(names(m).first(), QStringLiteral("sub"));
        QVERIFY(m.data(m.index(0), DirModel::IsDirRole).toBool());
    }

    void stepSkipsVideos()
    {
        DirModel m;
        load(m, m_tmp.path());
        QCOMPARE(m.stepFrom(1, -1, true), -1); // clip.mkv is the only thing before
        QCOMPARE(m.stepFrom(1, 2, true), 3);
        QCOMPARE(m.stepFrom(0, 1, false), 1);
    }

    void watcherAddsAndRemovesInPlace()
    {
        QTemporaryDir tmp;
        const QDir d(tmp.path());
        for (const char *n : {"a1.jpg", "a3.jpg", "a5.jpg"})
            QVERIFY(testutil::touch(d.filePath(n)));
        DirModel m;
        load(m, tmp.path());
        QSignalSpy inserted(&m, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&m, &QAbstractItemModel::rowsRemoved);
        QSignalSpy reset(&m, &QAbstractItemModel::modelReset);

        QVERIFY(testutil::touch(d.filePath("a2.jpg")));
        QVERIFY(testutil::touch(d.filePath("a10.jpg")));
        QTRY_COMPARE_WITH_TIMEOUT(m.rowCount(), 5, 5000);
        QCOMPARE(names(m), (QStringList{"a1.jpg", "a2.jpg", "a3.jpg", "a5.jpg", "a10.jpg"}));
        QCOMPARE(inserted.count(), 2);

        QVERIFY(QFile::remove(d.filePath("a3.jpg")));
        QTRY_COMPARE_WITH_TIMEOUT(m.rowCount(), 4, 5000);
        QCOMPARE(names(m), (QStringList{"a1.jpg", "a2.jpg", "a5.jpg", "a10.jpg"}));
        QCOMPARE(removed.count(), 1);
        QCOMPARE(reset.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TstDirModel)
#include "tst_dirmodel.moc"
