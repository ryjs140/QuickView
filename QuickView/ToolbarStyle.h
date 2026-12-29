#pragma once

#include "ThemePalette.h"
#include <algorithm>
#include <cmath>

namespace QuickView::UI::ToolbarStyle {

inline D2D1_COLOR_F Tint(float gray, D2D1_COLOR_F color, float weight, float alpha = 1.f) {
    return {std::lerp(gray, color.r, weight), std::lerp(gray, color.g, weight),
            std::lerp(gray, color.b, weight), alpha};
}

// Keep the selected hue while limiting the brightness on pale glass, or
// lifting very dark colours towards white on dark glass.
inline D2D1_COLOR_F Ink(D2D1_COLOR_F color, bool light) {
    if (light) {
        constexpr float maxLuminance = .17f;
        const float brightness = Theme::ComputeApproxLinearLuminance(color);
        if (brightness > maxLuminance)
            return Tint(0.f, color, std::sqrt(maxLuminance / brightness));
    } else {
        constexpr float minLuma = .72f;
        const float luma = .2126f * color.r + .7152f * color.g + .0722f * color.b;
        if (luma < minLuma)
            return Tint(1.f, color, (1.f - minLuma) / (1.f - luma));
    }
    return color;
}

// Only the highlight is inset. The entire rectangular cell still accepts
// clicks, including on the narrower playback buttons in compact windows.
inline D2D1_ELLIPSE HoverDisk(const D2D1_RECT_F& cell) {
    constexpr float diameterRatio = 42.f / 48.f;
    const float radius = (std::min)(cell.right - cell.left, cell.bottom - cell.top) * diameterRatio / 2;
    return {{(cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2}, radius, radius};
}

struct ButtonHoverStyle {
    D2D1_COLOR_F fill, edge, icon, active, warning;
};

inline ButtonHoverStyle ButtonHover(const Theme::ThemePalette& palette, bool highContrast) {
    if (highContrast) {
        auto fill = palette.panelBg;
        fill.a = 1.f;
        return {fill, palette.text, palette.text, palette.text, palette.text};
    }
    // Give the accent a light or dark base of its own so the hue of the
    // photo under the glass cannot turn the highlight muddy.
    const auto accent = palette.accentText;
    const auto active = Ink(accent, palette.isLight);
    const auto warning = Ink(palette.error, palette.isLight);
    if (palette.isLight)
        return {Tint(1.f, accent, .085f, .86f), {1,1,1,.82f}, Tint(.055f, active, .73f), active, warning};
    return {Tint(.12f, accent, .17f, .93f), Tint(1.f, accent, .25f, .36f),
            Tint(1.f, accent, .12f), active, warning};
}

} // namespace QuickView::UI::ToolbarStyle
