#pragma once
#include <algorithm>
#include <cmath>

namespace PhotoSeek {
// The visible rail aligns with the outer icons. Keep the wider hit area
// independent of the narrow playhead, including at the first and last image.
inline constexpr float EndPadding = 15.f;
inline constexpr float ThumbHitRadius = 5.f;
inline constexpr float RailOffset = 12.f;

struct Rail {
    float centerY, thickness;
    float thumbWidth, thumbHeight;
    float gapExtent;
};

inline Rail RailAt(float top, float scale, bool overThumb, bool dragging) {
    // Snap the horizontal edges, not the index. Keep a sharp rail at fractional DPI.
    const float thickness = std::round(2.f * scale);
    const float center = std::round(top + RailOffset * scale - thickness / 2) + thickness / 2;
    const float width = (dragging ? 5.f : overThumb ? 4.f : 3.f) * scale;
    return {center, thickness, width, (dragging || overThumb ? 12.f : 10.f) * scale,
            width / 2 + 2.5f * scale};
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

inline float PreviewCenter(float x, float width, float scale) {
    const float margin = (std::min)(width / 2, 84 * scale);
    return std::clamp(x, margin, width - margin);
}
}
