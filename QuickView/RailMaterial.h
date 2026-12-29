#pragma once

#include "ThemePalette.h"
#include <cmath>

namespace PhotoSeek {

struct RailMaterial {
    D2D1_COLOR_F start, end;
};

// Tint a neutral surface with the user's accent. The rail stays quieter
// than the active button, including with highly saturated custom colors.
inline RailMaterial MaterialFor(const QuickView::UI::Theme::ThemePalette& palette) {
    const auto tint = [](float gray, D2D1_COLOR_F accent, float weight) -> D2D1_COLOR_F {
        return {std::lerp(gray, accent.r, weight), std::lerp(gray, accent.g, weight),
                std::lerp(gray, accent.b, weight), 1.f};
    };
    if (palette.isLight)
        return {tint(.65f, palette.accentFill, .23f), tint(.38f, palette.accentText, .36f)};
    return {tint(.64f, palette.accentFill, .25f), tint(.80f, palette.accentText, .28f)};
}

} // namespace PhotoSeek
