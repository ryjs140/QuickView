#pragma once

#include "GeekGlass.h"
#include <array>
#include <cmath>

namespace QuickView::Gallery {

// The full grid has a stationary, full-window background. Keep just that
// image, never thumbnails or selections. All coordinates here are pixels.
class GridBackdrop {
    using Glass = UI::GeekGlass::GeekGlassConfig;
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
public:
    struct Style {
        float width, height;
        UI::GeekGlass::ThemeMode theme;
        int tintProfile;
        bool borders;
        float opacity, tint, specular, shadow, blur, stroke;
        std::array<float, 4> color;
        std::array<float, 6> transform;

        bool operator==(const Style&) const = default;
    };

    static Style Describe(const Glass& g, bool borders) noexcept {
        const auto& c = g.customTintColor;
        const auto& t = g.backgroundTransform;
        return {g.panelBounds.right, g.panelBounds.bottom, g.theme, g.tintProfile, borders,
                g.opacity, g.tintAlpha, g.specularOpacity, g.shadowOpacity, g.blurStandardDeviation,
                g.strokeWeight, {c.r, c.g, c.b, c.a}, {t._11, t._12, t._21, t._22, t._31, t._32}};
    }

    static bool Fits(float width, float height) noexcept {
        // At most 40 MiB of BGRA8, including 4K and portrait monitors.
        return width > 0 && height > 0 && double(width) * height <= 4096.0 * 2560.0 &&
               std::floor(width) == width && std::floor(height) == height;
    }

    void Reset() noexcept { *this = {}; }

    template<class Draw>
    void Render(ID2D1DeviceContext* dc, const Glass& glass, bool borders, Draw draw) {
        const auto style = Describe(glass, borders);
        float dpiX, dpiY;
        dc->GetDpi(&dpiX, &dpiY);
        if (!Fits(style.width, style.height) || dpiX != 96 || dpiY != 96 ||
            !glass.enableGeekGlass || !glass.pBackgroundCommandList) {
            Reset();
            draw();
            return;
        }

        Ptr<ID2D1Device> device;
        dc->GetDevice(&device);
        if (m_device.Get() != device.Get() || m_source.Get() != glass.pBackgroundCommandList ||
            m_style != style) {
            // Wait for a repeat before allocating. During resize or playback,
            // a constantly changing image is cheaper to draw directly.
            Reset();
            m_device = device;
            m_source = glass.pBackgroundCommandList;
            m_style = style;
            draw();
            return;
        }
        if (!m_bitmap && !m_failed) {
            const auto size = D2D1::SizeU(static_cast<UINT32>(style.width), static_cast<UINT32>(style.height));
            const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            if (SUCCEEDED(dc->CreateBitmap(size, nullptr, 0, &props, &m_bitmap))) {
                Ptr<ID2D1Image> surface;
                D2D1_MATRIX_3X2_F transform;
                dc->GetTarget(&surface);
                dc->GetTransform(&transform);
                dc->SetTarget(m_bitmap.Get());
                dc->SetTransform(D2D1::Matrix3x2F::Identity());
                dc->Clear(D2D1::ColorF(0, 0, 0, 0));
                draw();
                // Restore the DirectComposition atlas offset before sampling.
                dc->SetTarget(surface.Get());
                dc->SetTransform(transform);
            } else {
                m_failed = true;
            }
        }
        if (m_bitmap) {
            dc->DrawBitmap(m_bitmap.Get(), &glass.panelBounds, 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr);
        } else {
            draw();
        }
    }

private:
    Ptr<ID2D1Device> m_device;
    Ptr<ID2D1CommandList> m_source; // Hold the original to prevent address reuse.
    Ptr<ID2D1Bitmap1> m_bitmap;
    Style m_style{};
    bool m_failed = false;
};

} // namespace QuickView::Gallery
