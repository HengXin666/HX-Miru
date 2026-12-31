// NaturalSort must order names the way Dolphin's "Sort by name" does
#include "DirScan.h"
#include "NaturalSort.h"

#include <QtTest>

using mitemite::NaturalSort;

class TstNaturalSort : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { qputenv("LC_ALL", "en_US.UTF-8"); }

    void pairs_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::newRow("numeric") << "img2.png" << "img10.png";
        QTest::newRow("leading zeros") << "img2.png" << "img010.png";
        QTest::newRow("cjk episode") << QStringLiteral("第2话.mkv") << QStringLiteral("第10话.mkv");
        QTest::newRow("mixed case") << "apple.jpg" << "Banana.jpg";
        QTest::newRow("mixed case 2") << "Apple.jpg" << "banana.jpg";
        QTest::newRow("base before ext") << "a.png" << "a-1.png";
        QTest::newRow("base then extension") << "photo.jpg" << "photo.png";
        QTest::newRow("multi number") << "v1.2.jpg" << "v1.10.jpg";
        QTest::newRow("cjk vs latin digits") << QStringLiteral("图2.png") << QStringLiteral("图11.png");
        QTest::newRow("big numbers") << "frame_999.png" << "frame_1000.png";
    }

    void pairs()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        const NaturalSort sort;
        QVERIFY2(sort.compare(a, b) < 0, qPrintable(a + " < " + b));
        QVERIFY2(sort.compare(b, a) > 0, qPrintable(b + " > " + a));
    }

    void caseOnlyDifferenceIsStable()
    {
        const NaturalSort sort;
        QVERIFY(sort.compare("A.png", "a.png") != 0);
        QCOMPARE(sort.compare("a.png", "a.png"), 0);
        QVERIFY((sort.compare("A.png", "a.png") < 0) == !(sort.compare("a.png", "A.png") < 0));
    }

    void listOrder()
    {
        QStringList names{
            "img10.jpg", "IMG1.jpg", "img2.jpg", "img1.png", QStringLiteral("第10话.mkv"), QStringLiteral("第2话.mkv"),
            "b.jpg",     "A.jpg"};
        std::sort(names.begin(), names.end(), NaturalSort());
        const QStringList want{"A.jpg",
                               "b.jpg",
                               "IMG1.jpg",
                               "img1.png",
                               "img2.jpg",
                               "img10.jpg",
                               QStringLiteral("第2话.mkv"),
                               QStringLiteral("第10话.mkv")};
        QCOMPARE(names, want);
    }

    void dirsFirst()
    {
        mitemite::DirEntry dir{"/x/zz", "zz", 0, {}, mitemite::MediaKind::Other, true};
        mitemite::DirEntry file{"/x/a.png", "a.png", 1, {}, mitemite::MediaKind::Image, false};
        QVERIFY(mitemite::entryLess(dir, file));
        QVERIFY(!mitemite::entryLess(file, dir));
    }
};

QTEST_GUILESS_MAIN(TstNaturalSort)
#include "tst_naturalsort.moc"
