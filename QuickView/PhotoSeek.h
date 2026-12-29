#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace PhotoSeek {
// The file scale runs between the tangency points. A pointer in the curved
// shoulder still selects the first or last file.
inline constexpr float PixelTolerance = .5f;
inline constexpr float HitAbove = 10.f;
inline constexpr float HitBelow = 6.f;
inline constexpr float RailThickness = 3.5f;
inline constexpr float DragRadius = 6.f;
inline constexpr float DragRim = 1.5f;

// A manually narrowed window or a low maximum screen percentage can leave
// very little space above the rail. Keep the centre free of hover padding
// without taking away the rail or the rim of the drag-only circle.
inline float HoverTop(float toolbarTop, float windowHeight, float scale, bool expanded) {
    const float normal = toolbarTop - (expanded ? 36.f : HitAbove) * scale;
    constexpr float dragClearance = DragRadius - RailThickness * .5f + 1.f;
    const float centreLimit = (std::min)(windowHeight * .5f + 4.f * scale,
                                         toolbarTop - dragClearance * scale);
    return (std::max)(normal, centreLimit);
}

struct Rail {
    float centerY, thickness, radius, rim;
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

// The disk can overhang the pointer band during capture. Keep both the rail
// silhouette and the button hit targets fixed through press, drag and release.
inline Rail RailAt(float top, float scale, bool dragging) {
    const float thickness = (std::max)(1.f, std::round(RailThickness * scale));
    return {top + thickness / 2, thickness, dragging ? DragRadius * scale : 0.f,
            dragging ? (std::max)(1.f, DragRim * scale) : 0.f};
}

// Reserve the same space before and during a drag. In the shortest manual
// windows this borrows a few pixels from the bottom margin, so the disk
// clears the central 12 DIP of the picture even at fractional DPI.
inline float MinRailTop(float availableHeight, float scale) {
    constexpr float halfClearance = 6.f;
    const auto disk = RailAt(0.f, scale, true);
    return std::ceil(availableHeight * .5f + halfClearance * scale + disk.radius - disk.centerY);
}

// Keep lighting and drag feedback continuous even for a two-file directory.
// A simple click never flashes a handle. Returning to the starting pixel
// after a drag keeps the handle visible until release or capture loss.
struct RailPointer {
    float x = 0, start = 0;
    bool dragged = false;

    void Press(float at) { x = start = at; dragged = false; }
    bool Move(float at, bool captured) {
        const bool moved = at != x;
        x = at;
        if (captured && moved) dragged = true;
        return moved;
    }
    void Release() { dragged = false; }
};

struct LightPosition { float x, y; };

inline LightPosition LightAt(float x, float left, float right, float r, const Rail& rail) {
    // Follow the normal of the visible arc. Stop before the tapered tip so
    // the highlight doesn't disappear if the pointer moves past the control.
    const float radius = (std::max)(1.f, r - rail.thickness * .5f);
    const float tangent = std::clamp(x, left, right);
    const float dx = std::clamp(x - tangent, -.68f * radius, .68f * radius);
    return {tangent + dx, rail.centerY + (dx == 0 ? 0.f :
            radius - std::sqrt(radius * radius - dx * dx))};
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

inline constexpr float GlassInset = 3.5f;
inline constexpr float GlassRadius = 12.f;
// Convert existing preview percentages to the same inner height as before.
// The reference width is also the thumbnail cache budget, not a frame width.
inline constexpr float ReferenceAspect = 16.f / 10.f;
inline constexpr float BadgeHeight = 19.f;
inline constexpr float BadgeGap = 5.f;

inline float PreferredImageWidth(float scale, float percent) {
    return (160 * PreviewPercent(percent) / 100 - 2 * GlassInset) * scale;
}

inline float PreferredImageHeight(float scale, float percent) {
    return PreferredImageWidth(scale, percent) / ReferenceAspect;
}

// The counter has its own row above the glass. One uniform bitmap transform
// determines both the inner rectangle and the equally padded outer frame.
struct PreviewLayout {
    float centerX, top, bottom, halfWidth;
    float imageWidth, imageHeight, imageCenterY, badgeTop, usableWidth;
    float bitmapScale, imageRadius;
};

inline PreviewLayout LayoutPreview(float x, float windowWidth, float bottom,
                                   float scale, float percent, float controlWidth = 0,
                                   float bitmapWidth = 0, float bitmapHeight = 0) {
    const float margin = 4 * scale;
    const float pad = GlassInset * scale;
    // In a very short window use the space left of the caption controls.
    const float controlsBottom = 40 * scale;
    const float fixed = (BadgeHeight + BadgeGap) * scale + 2 * pad;
    const bool below = controlWidth > 0 && bottom >= controlsBottom + fixed + 16 * scale;
    const float usable = (std::max)(0.f, windowWidth - (below ? 0.f : controlWidth));
    const float room = (std::max)(0.f, bottom - (below ? controlsBottom : margin) - fixed);
    const float available = (std::max)(0.f, usable - 2 * (margin + pad));
    const float desiredHeight = (std::min)(PreferredImageHeight(scale, percent), room);
    const bool known = std::isfinite(bitmapWidth) && std::isfinite(bitmapHeight) &&
                       bitmapWidth > 0.f && bitmapHeight > 0.f;
    // While decoding, only the badge uses the reference bounds. Never paint
    // a guessed glass rectangle that will jump to a different aspect ratio.
    const float sourceWidth = known ? bitmapWidth : ReferenceAspect;
    const float sourceHeight = known ? bitmapHeight : 1.f;
    const float fit = (std::min)(desiredHeight / sourceHeight, available / sourceWidth);
    const float imageWidth = sourceWidth * fit;
    const float imageHeight = sourceHeight * fit;
    const float curve = (std::min)((GlassRadius - GlassInset) * scale,
                                   .25f * (std::min)(imageWidth, imageHeight));
    const float half = imageWidth / 2 + pad;
    const float top = bottom - 2 * pad - imageHeight;
    const float safe = (std::min)(usable / 2, half + margin);
    const float cx = std::clamp(x, safe, usable - safe);
    return {cx, top, bottom, half, imageWidth, imageHeight, (top + bottom) / 2,
            top - (BadgeHeight + BadgeGap) * scale, usable, known ? fit : 0.f, curve};
}
}
