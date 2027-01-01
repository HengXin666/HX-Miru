#include "AbLoop.h"

#include <algorithm>

namespace mitemite {

AbLoop::AbLoop(QObject *parent)
    : QObject(parent)
{
}

AbLoop::Step AbLoop::cycle(double position)
{
    if (looping()) {
        clear();
        return Cleared;
    }
    if (!hasA()) {
        m_a = std::max(0.0, position);
        emit changed();
        return SetA;
    }
    if (std::abs(position - m_a) < kMinSpan)
        return TooShort;
    m_b = std::max(0.0, position);
    if (m_b < m_a)
        std::swap(m_a, m_b);
    emit changed();
    return SetB;
}

void AbLoop::clear()
{
    if (!hasA() && std::isnan(m_b))
        return;
    m_a = m_b = kUnset;
    emit changed();
}

} // namespace mitemite
