#pragma once

#include <algorithm>
#include <array>
#include <d2d1helper.h>
#include "ThemePalette.h"

namespace QuickView::UI::GeekGlass {

enum class Surface { Panel, Modal, Toast, Menu };

// The broad band carries reflected sky and violet tones across a curved
// surface. Large reading areas use a subtler version of the same material.
struct BandStop { float position; UINT32 day, night; };
inline constexpr std::array<BandStop, 6> kBand{{
    {0.00f, 0xB4E9FE, 0x0E3455},
    {0.21f, 0xDBF5FE, 0x193152},
    {0.39f, 0xF0F5FF, 0x1B2744},
    {0.62f, 0xCBDFF9, 0x111C33},
    {0.85f, 0xE4D4FC, 0x2A204C},
    {1.00f, 0xC6E5FF, 0x252E58},
}};
inline constexpr float kMaxInteriorSheen = 0.04f;

inline D2D1_COLOR_F FilmColor(bool light, Surface role, float density, float frost,
                              const D2D1_COLOR_F* tint, D2D1_COLOR_F reflection) noexcept {
    const float d = (std::clamp)(density, 0.0f, 1.0f);
    const float minimum = role == Surface::Toast ? (light ? 0.84f : 0.88f) :
                          role == Surface::Modal ? 0.80f : (light ? 0.72f : 0.78f);
    const float cover = minimum + (1.0f - minimum) * d * d;
    const float undercoat = (1.0f - cover) * d * (std::clamp)(frost, 0.0f, 1.0f);
    const float hue = role == Surface::Toast ? 1.0f : role == Surface::Panel ? 0.80f : 0.30f;
    D2D1_COLOR_F color = D2D1::ColorF(light ? 0xF2F5FB : 0x151925, cover + undercoat);
    color.r += (reflection.r - color.r) * hue;
    color.g += (reflection.g - color.g) * hue;
    color.b += (reflection.b - color.b) * hue;
    if (tint) {
        const float weight = undercoat / color.a;
        color.r += (tint->r - color.r) * weight;
        color.g += (tint->g - color.g) * weight;
        color.b += (tint->b - color.b) * weight;
    }
    return color;
}

// Bound every RGB channel of the gradient for readability checks. The result
// also works as a solid fallback when GPU effects are disabled.
inline D2D1_COLOR_F SurfaceColor(bool light, Surface role, float density, float frost = 0.0f,
                                 const D2D1_COLOR_F* tint = nullptr) noexcept {
    return FilmColor(light, role, density, frost, tint, D2D1::ColorF(light ? 0xB4D4F9 : 0x2A3458));
}

// Keep status hues and custom accents. Check against the least favourable
// possible backdrop, including the maximum interior highlight on dark glass.
inline D2D1_COLOR_F ReadableInk(const Theme::ThemePalette& theme, D2D1_COLOR_F surface,
                                D2D1_COLOR_F ink, float target = 5.0f) noexcept {
    const float rest = theme.isLight ? 0.0f : 1.0f - surface.a + kMaxInteriorSheen;
    const D2D1_COLOR_F worst{surface.r * surface.a + rest, surface.g * surface.a + rest,
                             surface.b * surface.a + rest, 1.0f};
    const float bg = Theme::ComputeApproxLinearLuminance(worst) + 0.05f;
    for (int i = 0; i < 6; ++i) {
        const float fg = Theme::ComputeApproxLinearLuminance(ink) + 0.05f;
        if (theme.isLight ? bg >= target * fg : fg >= target * bg) return ink;
        ink.r += (theme.text.r - ink.r) * 0.30f;
        ink.g += (theme.text.g - ink.g) * 0.30f;
        ink.b += (theme.text.b - ink.b) * 0.30f;
    }
    return theme.text;
}

} // namespace QuickView::UI::GeekGlass
