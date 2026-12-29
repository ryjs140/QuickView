#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PhotoSeek {
// The handle travels between the two tangency points. The shoulder beyond
// each endpoint remains clickable, without taking space from the buttons.
inline constexpr float ThumbHitRadius = 5.f;
inline constexpr float HitAbove = 10.f;
inline constexpr float HitBelow = 6.f;

// A manually narrowed window or a low maximum screen percentage can leave
// very little space above the rail. Keep the centre free of hover padding
// without taking any pixels away from the visible handle.
inline float HoverTop(float toolbarTop, float windowHeight, float scale, bool expanded) {
    const float normal = toolbarTop - (expanded ? 36.f : HitAbove) * scale;
    const float centreLimit = (std::min)(windowHeight * .5f + 4.f * scale,
                                         toolbarTop - ThumbHitRadius * scale);
    return (std::max)(normal, centreLimit);
}

struct Rail {
    float centerY, thickness, dotRadius, ring;
};

inline float Smooth(float t) { return t * t * (3.f - 2.f * t); }

// The seek index is always updated immediately. Limit redundant paints during
// a burst of mouse moves and stop requesting frames when the pointer rests.
class DragPaint {
    bool active = false, pending = false;

public:
    bool Active() const { return active; }
    bool RequestImmediate() {
        pending = active;
        active = true;
        return !pending;
    }
    bool Advance() {
        active = pending;
        pending = false;
        return active;
    }
};

// RailAt applies smoothstep once. Only the radius eases, never the selected
// file or the preview position. Direction changes resume at the visible size.
class HoverMotion {
    float value = 0, from = 0, target = 0;
    double start = 0;

public:
    float Value() const { return value; }
    bool Active() const { return value != target; }

    void Set(bool hovered, double now, bool animate) {
        const float next = hovered ? 1.f : 0.f;
        if (target != next) {
            target = next;
            from = value;
            start = now;
        }
        if (!animate) value = target;
    }

    bool Advance(double now, bool animate) {
        if (!Active()) return false;
        const float previous = value;
        const float step = static_cast<float>((std::max)(0.0, now - start) / 0.105);
        if (!animate || step >= std::abs(target - from)) value = target;
        else value = target > from ? from + step : from - step;
        return previous != value;
    }
};

inline Rail RailAt(float top, float scale, float hover, bool dragging) {
    const float thickness = (std::max)(1.f, std::round(2.f * scale));
    const float radius = dragging ? 5.f : 3.85f + .7f * Smooth(std::clamp(hover, 0.f, 1.f));
    return {top + thickness / 2, thickness, radius * scale, (std::max)(1.f, 1.05f * scale)};
}

// Outer boundary is the capsule. The inner edge approaches it along the
// circle normal with zero change in width at both ends. Tangents are with
// respect to t, for the cubic segments used by Direct2D.
struct ShoulderPoint { float x, y, dx, dy; };

inline ShoulderPoint Shoulder(float t, float radius, float thickness) {
    constexpr float sweep = 1.23f;
    const float a = (1.f - t) * sweep;
    const float u = std::sin(a), v = std::cos(a);
    const float r = radius - thickness * Smooth(t);
    const float d = thickness * 6.f * t * (1.f - t);
    return {radius - r * u, radius - r * v, sweep * r * v + d * u, -sweep * r * u + d * v};
}

// A two-button capsule still has a useful straight run at the minimum window
// size. Test the available travel, independent of how many actions are shown.
inline bool HasRailSpace(float travel, float availableHeight, float scale) {
    return travel >= 40.f * scale && availableHeight >= 130.f * scale;
}

inline float FrameCounterWidth(unsigned count, bool compact = false) {
    if (count < 2) return 0;
    int digits = 1;
    for (; count >= 10; count /= 10) ++digits;
    if (compact) return (std::max)(38.f, 12.f + 14.f * digits);
    return (std::max)(46.f, 24.f + 14.f * digits);
}

inline float FrameProgress(float x, float left, float right, float scale) {
    // A small dead zone at each end makes the first and last frame reachable.
    const float inset = 4.f * scale;
    return right > left + 2 * inset ? std::clamp((x - left - inset) / (right - left - 2 * inset), 0.f, 1.f) : 0.f;
}

inline unsigned FrameAt(float progress, unsigned total) {
    return total < 2 ? 0u : static_cast<unsigned>(std::round(
        double(std::clamp(progress, 0.f, 1.f)) * (total - 1)));
}

inline unsigned OffsetFrame(unsigned current, int steps, unsigned total) {
    if (total < 2) return 0;
    const auto offset = std::int64_t(steps) % total;
    return static_cast<unsigned>((std::int64_t(current) + offset + total) % total);
}

inline int IndexAt(float x, float left, float right, int count) {
    if (count < 2 || right <= left) return -1;
    const double fraction = std::clamp((double(x) - left) / (right - left), 0.0, 1.0);
    return static_cast<int>(std::lround(fraction * (count - 1)));
}
inline float Position(int index, float left, float right, int count) {
    if (count < 2 || right <= left) return left;
    return static_cast<float>(left + (right - left) * (std::clamp(index, 0, count - 1) / double(count - 1)));
}

// Keep the selected file when several indices share the thumb's pixel.
inline int HoverIndex(float x, float left, float right, int count, int current, float radius) {
    if (count < 2 || right <= left) return -1;
    if (current >= 0 && current < count && std::abs(x - Position(current, left, right, count)) <= radius)
        return current;
    return IndexAt(x, left, right, count);
}

inline constexpr float PreviewMinPercent = 75.f;
inline constexpr float PreviewMaxPercent = 200.f;
inline constexpr float PreviewDefaultPercent = 100.f;
inline constexpr float PreviewStepPercent = 5.f;

inline float PreviewPercent(float value) {
    return std::isfinite(value) ? std::clamp(value, PreviewMinPercent, PreviewMaxPercent)
                                : PreviewDefaultPercent;
}

// Keep fractional wheel input local to one Ctrl+wheel gesture. Discard
// outward motion at a limit so that reversing works on the very next notch.
class PreviewWheel {
    int remainder = 0;
    bool adjusting = false;

public:
    bool Adjusting() const { return adjusting; }

    float Apply(float percent, int delta, int unitsPerNotch) {
        if (!delta || unitsPerNotch <= 0) return percent;
        const int total = remainder + delta;
        const int steps = total / unitsPerNotch;
        remainder = total % unitsPerNotch;
        if (steps) adjusting = true;
        const float next = PreviewPercent(percent + steps * PreviewStepPercent);
        if ((next == PreviewMaxPercent && remainder > 0) ||
            (next == PreviewMinPercent && remainder < 0)) remainder = 0;
        return next;
    }

    bool Reset() {
        const bool wasAdjusting = adjusting;
        adjusting = false;
        remainder = 0;
        return wasAdjusting;
    }
};

inline float PreferredImageWidth(float scale, float percent) {
    return (160 * PreviewPercent(percent) / 100 - 12) * scale;
}

// Geometry is determined before a cache lookup. Only the contents of the
// image area change when a decode finishes, fails or replaces a smaller hit.
struct PreviewLayout {
    float centerX, top, bottom, halfWidth;
    float imageWidth, imageHeight, imageCenterY, captionTop;
};

inline PreviewLayout LayoutPreview(float x, float windowWidth, float bottom,
                                   float scale, float percent) {
    const float margin = 4 * scale;
    const float captionTop = bottom - 24 * scale;
    const float preferredWidth = PreferredImageWidth(scale, percent) + 12 * scale;
    const float width = (std::min)(preferredWidth, (std::max)(0.f, windowWidth - 2 * margin));
    const float imageWidth = (std::max)(0.f, width - 12 * scale);
    const float availableHeight = (std::max)(0.f, captionTop - 2 * margin);
    const float imageHeight = (std::min)(imageWidth * (96.f / 148.f), availableHeight);
    const float top = captionTop - imageHeight - margin;
    const float inset = (std::min)(windowWidth / 2, width / 2 + margin);
    const float cx = std::clamp(x, inset, windowWidth - inset);
    return {cx, top, bottom, width / 2, imageWidth, imageHeight,
            top + margin + imageHeight / 2, captionTop};
}
}
