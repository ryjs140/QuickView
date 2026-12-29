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

inline constexpr float PreviewMinPercent = 75.f;
inline constexpr float PreviewMaxPercent = 200.f;
inline constexpr float PreviewDefaultPercent = 100.f;

inline float PreviewPercent(float value) {
    return std::isfinite(value) ? std::clamp(value, PreviewMinPercent, PreviewMaxPercent)
                                : PreviewDefaultPercent;
}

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
