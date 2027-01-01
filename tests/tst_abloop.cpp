// AbLoop: L sets A, then B (swapped when earlier), then clears; a too-short span keeps A
#include "AbLoop.h"

#include <QSignalSpy>
#include <QtTest>

using mitemite::AbLoop;

class TstAbLoop : public QObject
{
    Q_OBJECT

private slots:
    void cycleSetsAThenBThenClears()
    {
        AbLoop l;
        QSignalSpy changed(&l, &AbLoop::changed);
        QVERIFY(!l.hasA());
        QCOMPARE(l.cycle(12.5), AbLoop::SetA);
        QVERIFY(l.hasA());
        QVERIFY(!l.looping());
        QCOMPARE(l.a(), 12.5);
        QVERIFY(std::isnan(l.b()));
        QCOMPARE(l.cycle(30), AbLoop::SetB);
        QVERIFY(l.looping());
        QCOMPARE(l.b(), 30.0);
        QCOMPARE(l.cycle(31), AbLoop::Cleared);
        QVERIFY(!l.hasA());
        QVERIFY(!l.looping());
        QCOMPARE(changed.size(), 3);
    }

    void bBeforeASwaps()
    {
        AbLoop l;
        l.cycle(40);
        QCOMPARE(l.cycle(10), AbLoop::SetB);
        QCOMPARE(l.a(), 10.0);
        QCOMPARE(l.b(), 40.0);
    }

    void tooShortKeepsA()
    {
        AbLoop l;
        l.cycle(5);
        QSignalSpy changed(&l, &AbLoop::changed);
        QCOMPARE(l.cycle(5.1), AbLoop::TooShort);
        QCOMPARE(l.cycle(4.9), AbLoop::TooShort);
        QVERIFY(changed.isEmpty());
        QCOMPARE(l.a(), 5.0);
        QVERIFY(!l.looping());
        QCOMPARE(l.cycle(5 + AbLoop::kMinSpan), AbLoop::SetB);
    }

    void clearIsIdempotent()
    {
        AbLoop l;
        QSignalSpy changed(&l, &AbLoop::changed);
        l.clear();
        QVERIFY(changed.isEmpty());
        l.cycle(3);
        l.clear(); // A alone clears too (Shift+L, a new file)
        l.clear();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(l.cycle(8), AbLoop::SetA);
    }

    void negativeClampsToStart()
    {
        AbLoop l;
        l.cycle(-1);
        QCOMPARE(l.a(), 0.0);
    }
};

QTEST_GUILESS_MAIN(TstAbLoop)
#include "tst_abloop.moc"
