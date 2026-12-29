#pragma once

#include <algorithm>
#include <cmath>

namespace QuickView::Motion {

// A critically damped step, sampled at the display clock. Only the residual
// error is tapered over the last half so the last frame reaches exact rest.
// This also lets the frame clock sleep at a deterministic time on slow GPUs.
class ToolbarSpring {
public:
    static constexpr double Reveal = .380, Dismiss = .420;
    static constexpr double PreviewIn = .205, PreviewOut = .165;
    static constexpr double ButtonIn = .120, ButtonOut = .090;
    static constexpr float Lift = 6.0f;

    float Value() const noexcept { return static_cast<float>(m_value); }
    bool Active() const noexcept { return m_duration > 0; }
    bool Target() const noexcept { return m_goal != 0; }

    void Snap(bool visible) noexcept {
        m_value = m_goal = visible ? 1.0 : 0.0;
        m_duration = m_velocity = 0;
    }

    void Set(bool visible, double now, double duration) noexcept {
        if (duration <= 0) return Snap(visible);
        if (visible == Target()) return;
        // Resolve the interrupted trajectory at the input timestamp. Preserve
        // both position and derivative, including a change before the next tick.
        Advance(now);
        m_start = now;
        m_goal = visible ? 1.0 : 0.0;
        m_offset = m_value - m_goal;
        m_speed = m_velocity;
        m_duration = (m_offset == 0 && m_speed == 0) ? 0 : duration;
    }

    bool Advance(double now) noexcept {
        if (!Active()) return false;
        const float before = Value();
        if (now >= m_start + m_duration) {
            Snap(Target());
        } else {
            const double t = (std::max)(0.0, now - m_start);
            const double w = 5.0 / m_duration;
            const double decay = std::exp(-w * t);
            const double b = m_speed + w * m_offset;
            const double error = (m_offset + b * t) * decay;
            const double u = (std::max)(0.0, 2 * t / m_duration - 1);
            const double tail = (1 - u) * (1 - u) * (1 + 2 * u);
            const double derivative = -12 * u * (1 - u) / m_duration;
            m_value = std::clamp(m_goal + error * tail, 0.0, 1.0);
            m_velocity = (b * decay - w * error) * tail + error * derivative;
        }
        return before != Value();
    }

private:
    double m_goal = 0, m_value = 0, m_velocity = 0;
    double m_start = 0, m_duration = 0, m_offset = 0, m_speed = 0;
};

// A cached thumbnail follows the pointer immediately. Only a bitmap that
// replaces a visible loading surface needs its own short dissolve.
class PreviewContent {
public:
    float Observe(int index, bool ready, bool animate, double now) noexcept {
        if (index != m_index || !ready || !animate) {
            m_index = index;
            m_alpha.Snap(ready);
        } else if (!m_alpha.Target()) {
            m_alpha.Set(true, now, .145);
        }
        return m_alpha.Value();
    }
    bool Active() const noexcept { return m_alpha.Active(); }
    bool Advance(double now) noexcept { return m_alpha.Advance(now); }

private:
    int m_index = -1;
    ToolbarSpring m_alpha;
};

} // namespace QuickView::Motion
