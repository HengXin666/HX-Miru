// 长按临时倍速, as on Bilibili: holding → or a long press on the picture plays at a temporary speed, ↑↓ change it
// while held, and letting go returns to the speed from before. A short press of → stays a seek (tapped).
//   Idle --press--> Pending --delay--> Holding --release--> Idle (speedRequested(base))
//                   Pending --release--> Idle (tapped)
// hold() enters Holding at once, for a long press that already waited. speedRequested carries every speed the
// player should take: the hold speed on entering, each gear change, and the base speed on leaving.
#pragma once

#include <QList>
#include <QObject>
#include <QTimer>
#include <QVariantList>

namespace mitemite {

class SpeedHold : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool holding READ holding NOTIFY holdingChanged)
    // the speed while holding; defaultSpeed otherwise
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(double defaultSpeed READ defaultSpeed WRITE setDefaultSpeed NOTIFY defaultSpeedChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(QVariantList gears READ gearValues CONSTANT)

public:
    enum class State { Idle, Pending, Holding };
    static const QList<double> &gears();
    // the nearest gear, for a saved default that is not one
    static double snap(double speed);

    explicit SpeedHold(QObject *parent = nullptr);

    State state() const { return m_state; }
    bool holding() const { return m_state == State::Holding; }
    double speed() const { return holding() ? m_speed : m_default; }
    double defaultSpeed() const { return m_default; }
    void setDefaultSpeed(double s);
    int delay() const { return m_timer.interval(); }
    void setDelay(int ms);
    QVariantList gearValues() const;

    // Key down with the player at currentSpeed; a repeat while Pending or Holding does nothing
    Q_INVOKABLE void press(double currentSpeed);
    // Straight into Holding (a long press on the picture); nothing while already Holding
    Q_INVOKABLE void hold(double currentSpeed);
    Q_INVOKABLE void release();
    // Leaves without a tap, the base speed back when it was Holding (the file changed, the player closed)
    Q_INVOKABLE void cancel();
    // Next (+1) or previous (-1) gear while Holding, clamped at the ends; false when not Holding
    Q_INVOKABLE bool step(int direction);

signals:
    void holdingChanged();
    void speedChanged();
    void defaultSpeedChanged();
    void delayChanged();
    void tapped();
    void speedRequested(double speed);

private:
    void enterHolding();
    void leave(bool tap);

    State m_state = State::Idle;
    double m_base = 1;
    double m_speed = 2;
    double m_default = 2;
    QTimer m_timer;
};

} // namespace mitemite
