// SpeedHold: a short press seeks, a held one plays at the hold speed, ↑↓ change gear, letting go restores
#include "SpeedHold.h"

#include <QSignalSpy>
#include <QtTest>

using mitemite::SpeedHold;

class TstSpeedHold : public QObject
{
    Q_OBJECT

private:
    static QList<double> speeds(const QSignalSpy &spy)
    {
        QList<double> out;
        for (const QList<QVariant> &args : spy)
            out.append(args.first().toDouble());
        return out;
    }

private slots:
    void shortPressTaps()
    {
        SpeedHold h;
        h.setDelay(200);
        QSignalSpy tapped(&h, &SpeedHold::tapped);
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        h.press(1);
        QCOMPARE(h.state(), SpeedHold::State::Pending);
        h.release();
        QCOMPARE(tapped.size(), 1);
        QVERIFY(speed.isEmpty());
        QCOMPARE(h.state(), SpeedHold::State::Idle);
        QTest::qWait(300); // the pending timer was stopped: nothing fires later
        QVERIFY(speed.isEmpty());
    }

    void heldPressSpeedsUpAndRestores()
    {
        SpeedHold h;
        h.setDelay(30);
        QSignalSpy tapped(&h, &SpeedHold::tapped);
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        h.press(1.25);
        QTRY_VERIFY(h.holding());
        QCOMPARE(h.speed(), 2.0);
        h.release();
        QVERIFY(!h.holding());
        QVERIFY(tapped.isEmpty());
        QCOMPARE(speeds(speed), (QList<double>{2.0, 1.25}));
    }

    // key auto-repeat while pending or holding must not restart the wait or change the base speed
    void repeatsIgnored()
    {
        SpeedHold h;
        h.setDelay(30);
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        h.press(1);
        h.press(3);
        QTRY_VERIFY(h.holding());
        h.press(2); // the player is at 2 now; still restores 1
        h.release();
        QCOMPARE(speeds(speed), (QList<double>{2.0, 1.0}));
    }

    void gearsWhileHolding()
    {
        SpeedHold h;
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        QVERIFY(!h.step(1)); // idle: the caller does its usual thing (volume)
        h.hold(1);
        QVERIFY(h.step(1));
        QVERIFY(h.step(1));
        QVERIFY(h.step(1)); // clamped at 4
        QCOMPARE(h.speed(), 4.0);
        QVERIFY(h.step(-1));
        QCOMPARE(h.speed(), 3.0);
        h.release();
        QCOMPARE(speeds(speed), (QList<double>{2.0, 3.0, 4.0, 3.0, 1.0}));
        // the next hold starts at the default again
        h.hold(1);
        QCOMPARE(h.speed(), 2.0);
    }

    void defaultSnapsToAGear()
    {
        SpeedHold h;
        h.setDefaultSpeed(3);
        QCOMPARE(h.defaultSpeed(), 3.0);
        h.setDefaultSpeed(2.6);
        QCOMPARE(h.defaultSpeed(), 3.0);
        h.setDefaultSpeed(0.5);
        QCOMPARE(h.defaultSpeed(), 1.5);
        h.hold(1);
        QCOMPARE(h.speed(), 1.5);
        QVERIFY(h.step(-1));
        QCOMPARE(h.speed(), 1.5);
    }

    void cancelRestoresWithoutTap()
    {
        SpeedHold h;
        h.setDelay(30);
        QSignalSpy tapped(&h, &SpeedHold::tapped);
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        h.press(1);
        h.cancel();
        QVERIFY(tapped.isEmpty());
        QTest::qWait(80);
        QVERIFY(!h.holding());
        h.hold(0.75);
        h.cancel();
        QCOMPARE(speeds(speed), (QList<double>{2.0, 0.75}));
        h.release(); // idle: nothing
        QVERIFY(tapped.isEmpty());
    }

    // a long press while the key is pending: one hold, the base from the key press
    void holdDuringPending()
    {
        SpeedHold h;
        h.setDelay(10000);
        QSignalSpy speed(&h, &SpeedHold::speedRequested);
        h.press(1);
        h.hold(1.5);
        QVERIFY(h.holding());
        h.release();
        QCOMPARE(speeds(speed), (QList<double>{2.0, 1.0}));
    }
};

QTEST_GUILESS_MAIN(TstSpeedHold)
#include "tst_speedhold.moc"
