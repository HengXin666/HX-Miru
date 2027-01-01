// A-B 循环: cycle() steps 设 A → 设 B (the loop runs) → 清除, as mpv's l. Times are seconds; a point not set is NaN.
// B before A swaps them; a span under kMinSpan is refused and keeps A. The player hands a and b to mpv's
// ab-loop-a / ab-loop-b only while looping, since mpv loops A to the end of the file when B is unset.
#pragma once

#include <QObject>

#include <cmath>
#include <limits>

namespace mitemite {

class AbLoop : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double a READ a NOTIFY changed)
    Q_PROPERTY(double b READ b NOTIFY changed)
    Q_PROPERTY(bool hasA READ hasA NOTIFY changed)
    Q_PROPERTY(bool looping READ looping NOTIFY changed)

public:
    static constexpr double kMinSpan = 0.2;
    // what cycle() did
    enum Step { SetA, SetB, Cleared, TooShort };
    Q_ENUM(Step)

    explicit AbLoop(QObject *parent = nullptr);

    double a() const { return m_a; }
    double b() const { return m_b; }
    bool hasA() const { return !std::isnan(m_a); }
    bool looping() const { return hasA() && !std::isnan(m_b); }

    Q_INVOKABLE mitemite::AbLoop::Step cycle(double position);
    Q_INVOKABLE void clear();

signals:
    void changed();

private:
    static constexpr double kUnset = std::numeric_limits<double>::quiet_NaN();
    double m_a = kUnset;
    double m_b = kUnset;
};

} // namespace mitemite
