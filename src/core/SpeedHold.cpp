#include "SpeedHold.h"

#include <cmath>

namespace mitemite {

const QList<double> &SpeedHold::gears()
{
    static const QList<double> g{1.5, 2, 3, 4};
    return g;
}

double SpeedHold::snap(double speed)
{
    double best = gears().first();
    for (double g : gears())
        if (std::abs(g - speed) < std::abs(best - speed))
            best = g;
    return best;
}

SpeedHold::SpeedHold(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(350);
    connect(&m_timer, &QTimer::timeout, this, &SpeedHold::enterHolding);
}

void SpeedHold::setDefaultSpeed(double s)
{
    s = snap(s);
    if (s == m_default)
        return;
    m_default = s;
    emit defaultSpeedChanged();
    if (!holding())
        emit speedChanged();
}

void SpeedHold::setDelay(int ms)
{
    if (ms == m_timer.interval())
        return;
    m_timer.setInterval(ms);
    emit delayChanged();
}

QVariantList SpeedHold::gearValues() const
{
    QVariantList out;
    for (double g : gears())
        out.append(g);
    return out;
}

void SpeedHold::press(double currentSpeed)
{
    if (m_state != State::Idle)
        return;
    m_base = currentSpeed;
    m_state = State::Pending;
    m_timer.start();
}

void SpeedHold::hold(double currentSpeed)
{
    if (m_state == State::Holding)
        return;
    if (m_state == State::Idle)
        m_base = currentSpeed;
    enterHolding();
}

void SpeedHold::enterHolding()
{
    m_timer.stop();
    m_state = State::Holding;
    m_speed = m_default;
    emit holdingChanged();
    emit speedChanged();
    emit speedRequested(m_speed);
}

void SpeedHold::release()
{
    leave(true);
}

void SpeedHold::cancel()
{
    leave(false);
}

void SpeedHold::leave(bool tap)
{
    const State was = m_state;
    m_timer.stop();
    m_state = State::Idle;
    if (was == State::Pending && tap)
        emit tapped();
    if (was == State::Holding) {
        emit holdingChanged();
        emit speedChanged();
        emit speedRequested(m_base);
    }
}

bool SpeedHold::step(int direction)
{
    if (!holding())
        return false;
    const QList<double> &g = gears();
    double next = m_speed;
    if (direction > 0) {
        for (double v : g)
            if (v > m_speed) {
                next = v;
                break;
            }
    } else {
        for (auto it = g.crbegin(); it != g.crend(); ++it)
            if (*it < m_speed) {
                next = *it;
                break;
            }
    }
    if (next != m_speed) {
        m_speed = next;
        emit speedChanged();
        emit speedRequested(m_speed);
    }
    return true;
}

} // namespace mitemite
