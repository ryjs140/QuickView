#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>

namespace QuickView::Motion {

// steady_clock uses QPC on Windows. Keep the absolute timestamp in double
// precision, including on machines with long uptimes.
inline double Now() noexcept {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline double Interval(double hz) noexcept {
    return 1.0 / (hz > 1.0 && std::isfinite(hz) ? hz : 60.0);
}

// The fallback timer follows a fixed phase. Never replay missed frames.
inline double NextDeadline(double due, double now, double period) noexcept {
    if (due > now) return due;
    const double next = due + (std::floor((now - due) / period) + 1.0) * period;
    return next > now ? next : next + period;
}

// Count consumed refresh messages over wall time. An average of reciprocals
// of paint intervals inflates FPS on bursty input and thumbnail completions.
class Cadence {
public:
    // Always measure the callback. The debug panel can publish its counters
    // less often without making the measurement itself skip any frames.
    bool Sample(double now) noexcept {
        if (!m_started) {
            m_started = true;
            m_start = m_last = m_published = now;
            return true;
        }
        m_longest = (std::max)(m_longest, now - m_last);
        m_last = now;
        ++m_count;
        if (now - m_start >= 0.5) {
            m_rate = static_cast<float>(m_count / (now - m_start));
            m_maxMs = static_cast<float>(m_longest * 1000.0);
            m_start = now;
            m_count = 0;
            m_longest = 0;
        } else if (now - m_published < 0.1) {
            return false;
        }
        m_published = now;
        return true;
    }
    float Rate() const noexcept { return m_rate; }
    float MaxMs() const noexcept { return m_maxMs; }

private:
    double m_start = 0, m_last = 0, m_longest = 0, m_published = 0;
    unsigned m_count = 0;
    float m_rate = 0, m_maxMs = 0;
    bool m_started = false;
};

// A finite monotone Hermite segment. Retarget from the last displayed value,
// preserving velocity for continued wheel input, but never overshooting a turn.
class Tween {
public:
    void Start(float current, float goal, double now, double duration, float initialSlope = 1.65f) noexcept {
        const float distance = goal - current;
        const double slope = distance != 0.0f ? m_velocity * duration / distance : 0.0;
        m_slope = slope > 0.0 ? static_cast<float>(std::clamp(slope, 0.75, 3.0))
                              : std::clamp(initialSlope, 0.0f, 3.0f);
        // Several wheel events can arrive before the next refresh. Repeatedly
        // resetting the clock to the newest event would stall the animation.
        m_start = m_active ? (std::max)(m_sample, now - 0.025) : now;
        m_sample = m_start;
        m_duration = duration;
        m_from = current;
        m_goal = goal;
        m_progress = 0;
        m_active = true;
    }

    float Advance(double now) noexcept {
        if (!m_active || now >= m_start + m_duration) {
            Stop();
            return m_goal;
        }
        m_sample = (std::max)(m_sample, now);
        const float t = static_cast<float>((m_sample - m_start) / m_duration);
        const float a = m_slope - 2.0f;
        const float b = 3.0f - 2.0f * m_slope;
        m_progress = std::clamp(t * (m_slope + t * (b + a * t)), 0.0f, 1.0f);
        m_velocity = (m_goal - m_from) * (m_slope + t * (2.0f * b + 3.0f * a * t)) / m_duration;
        return std::lerp(m_from, m_goal, m_progress);
    }

    void Stop() noexcept { m_active = false; m_velocity = 0; m_progress = 1.0f; }
    bool Active() const noexcept { return m_active; }
    double LastSample() const noexcept { return m_sample; }
    float Goal() const noexcept { return m_goal; }
    float Progress() const noexcept { return m_progress; }

    // DirectComposition samples seconds from the start of a segment, not t in
    // [0, 1]. Export exactly the same polynomial that Advance() evaluates.
    struct Cubic {
        double start, duration;
        float constant, linear, quadratic, cubic;
    };
    Cubic Coefficients() const noexcept {
        const double dt = m_duration > 0 ? m_duration : 1.0;
        const double v = (m_goal - m_from) / dt;
        return {m_start, m_duration, m_from, static_cast<float>(v * m_slope),
                static_cast<float>(v * (3 - 2 * m_slope) / dt),
                static_cast<float>(v * (m_slope - 2) / (dt * dt))};
    }

private:
    double m_start = 0, m_sample = 0, m_duration = 0, m_velocity = 0;
    float m_from = 0, m_goal = 0, m_progress = 1, m_slope = 0;
    bool m_active = false;
};

inline void ScrollBy(Tween& motion, float& value, float delta, float low, float high,
                     bool animate, double now) noexcept {
    const float base = motion.Active() ? motion.Goal() : value;
    const float goal = std::clamp(base + delta, low, high);
    if (!animate || value == goal) {
        motion.Stop();
        value = goal;
    } else if (!motion.Active() || goal != base) {
        motion.Start(value, goal, now, 0.135);
    }
}

// Integrate exponential drag analytically. Euler steps give a different
// distance for a flick on a 60 Hz monitor and a 165 Hz monitor.
inline float IntegrateFling(float& velocity, float frictionAt60Hz, float dt) noexcept {
    const float rate = -60.0f * std::log(frictionAt60Hz);
    const float decay = std::exp(-rate * dt);
    const float distance = velocity * (1.0f - decay) / rate;
    velocity *= decay;
    return distance;
}

} // namespace QuickView::Motion
