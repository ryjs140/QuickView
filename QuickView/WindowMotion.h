#pragma once

#include "Motion.h"
#include <windows.h>
#include <optional>

namespace QuickView::Motion {

// Round absolute screen edges once, including on monitors left of the origin.
// Using a single progress value keeps a point inside both rectangles inside
// every intermediate rectangle as well.
inline RECT InterpolateWindow(const RECT& from, const RECT& to, float progress) noexcept {
    const auto edge = [progress](LONG a, LONG b) {
        return std::lround(std::lerp(static_cast<double>(a), static_cast<double>(b), progress));
    };
    return {edge(from.left, to.left), edge(from.top, to.top),
            edge(from.right, to.right), edge(from.bottom, to.bottom)};
}

// Navigation has a different pivot from zoom. The event point is the new
// centre, not the same fraction of the old and new image.
inline RECT CenterAtWheel(POINT point, LONG width, LONG height, const RECT& bounds) noexcept {
    width = (std::min)(width, bounds.right - bounds.left);
    height = (std::min)(height, bounds.bottom - bounds.top);
    const LONG x = std::clamp(point.x - width / 2, bounds.left, bounds.right - width);
    const LONG y = std::clamp(point.y - height / 2, bounds.top, bounds.bottom - height);
    return {x, y, x + width, y + height};
}

class WheelResize {
public:
    // Hold the last displayed edges while the next file decodes. Neither a
    // stale frame nor a later cursor movement should advance the old target.
    void Begin(std::optional<POINT> point) noexcept {
        m_point = point;
        m_waiting = point.has_value();
        m_interrupted = false;
        if (!point) {
            m_hoverOrigin.reset();
            m_motion.Stop();
        }
    }

    void Interrupt() noexcept {
        m_interrupted = m_point.has_value();
        m_hoverOrigin.reset();
        m_motion.Stop();
    }

    bool Interrupted() const noexcept { return m_interrupted; }
    const POINT* Anchor() const noexcept { return m_point && !m_interrupted ? &*m_point : nullptr; }
    bool Active() const noexcept { return !m_waiting && m_motion.Active(); }
    const RECT& Target() const noexcept { return m_target; }

    // Moving an HWND underneath a stationary pointer can generate mouse moves.
    // Wait for movement in screen coordinates, even if the target was clamped
    // to the work area and the pointer ended up over the seek rail.
    bool HoldingHover() const noexcept { return m_hoverOrigin.has_value(); }
    bool SuppressHoverAt(POINT screen, float uiScale) noexcept {
        if (!m_hoverOrigin) return false;
        if (Active()) return true;
        // Several small files can share the same window. Measure drift from
        // the last resize, not from each successive wheel notch.
        const LONG tolerance = (std::max)(2L, std::lround(2.0f * uiScale));
        if (std::abs(screen.x - m_hoverOrigin->x) <= tolerance &&
            std::abs(screen.y - m_hoverOrigin->y) <= tolerance) return true;
        m_hoverOrigin.reset();
        return false;
    }

    bool Fit(const RECT& current, LONG width, LONG height, const RECT& bounds,
             bool animate, double now) noexcept {
        if (!Anchor()) return false;
        const RECT centred = CenterAtWheel(*m_point, width, height, bounds);
        width = centred.right - centred.left;
        height = centred.bottom - centred.top;
        const LONG w = current.right - current.left, h = current.bottom - current.top;
        if (width != w || height != h) m_hoverOrigin = m_point;
        // Discard velocity after a slow decode. A quick repeat or preview
        // upgrade with the same destination should keep its original curve,
        // even if rounding finished the size change before the translation.
        if (m_waiting && now - m_motion.LastSample() > 0.025) m_motion.Stop();
        m_waiting = false;
        if (animate && m_motion.Active() && EqualRect(&centred, &m_target)) return true;
        const RECT target = width == w && height == h ? current : centred;
        const LONG dx = target.left - current.left, dy = target.top - current.top;
        const LONG dr = target.right - current.right, db = target.bottom - current.bottom;
        const LONG distance = (std::max)({std::abs(dx), std::abs(dy), std::abs(dr), std::abs(db)});
        const double alignment = double(dx) * (m_target.left - m_from.left) +
                                 double(dy) * (m_target.top - m_from.top) +
                                 double(dr) * (m_target.right - m_from.right) +
                                 double(db) * (m_target.bottom - m_from.bottom);
        m_from = current;
        m_target = target;
        if (!animate || distance <= 2 || w <= 0 || h <= 0) {
            m_motion.Stop();
            return false;
        }
        // More time for a large collapse or an off-centre move. Start gently,
        // carry velocity only in the same direction, and land at rest.
        const double change = (std::max)({std::abs(width - w) / double((std::max)(width, w)),
                                          std::abs(height - h) / double((std::max)(height, h)),
                                          distance / double((std::max)({w, h, width, height}))});
        if (alignment <= 0) m_motion.Stop();
        m_motion.Start(0, static_cast<float>(distance), now, 0.105 + 0.120 * (std::min)(1.0, change), 0.55f);
        return true;
    }

    RECT Advance(double now) noexcept {
        m_motion.Advance(now);
        return InterpolateWindow(m_from, m_target, m_motion.Progress());
    }

private:
    std::optional<POINT> m_point;
    bool m_waiting = false;
    bool m_interrupted = false;
    std::optional<POINT> m_hoverOrigin;
    RECT m_from{}, m_target{};
    Tween m_motion;
};

} // namespace QuickView::Motion
