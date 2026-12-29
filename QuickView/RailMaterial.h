#pragma once

#include "ToolbarStyle.h"

namespace PhotoSeek {

struct RailMaterial {
    D2D1_COLOR_F start, end, track, rim;
};

inline RailMaterial MaterialFor(const QuickView::UI::Theme::ThemePalette& palette, bool highContrast = false) {
    using QuickView::UI::ToolbarStyle::Tint;
    using QuickView::UI::ToolbarStyle::Ink;
    if (highContrast) {
        auto track = palette.panelBg;
        track.a = 1.f;
        return {palette.text, palette.text, track, {0,0,0,1}};
    }
    const bool light = palette.isLight;
    const auto start = Ink(Tint(light ? .86f : .45f, palette.accentFill, .85f), light);
    const auto end = Ink(Tint(light ? .12f : 1.f, palette.accentText, .91f), light);
    // A dark, accent-coloured ring holds the white disk against pale photos
    // even when the rail itself uses a much lighter dark-theme accent.
    return {start, end, Tint(light ? .96f : .10f, end, .10f, light ? .92f : .80f),
            Tint(.06f, Ink(palette.accentFill, true), .87f)};
}

} // namespace PhotoSeek
