#pragma once

#include "pch.h"
#include <wrl/client.h>

namespace QuickView {

// One small texture per displayed image. Its centre coincides with the image
// layer in model space, so changing the view never changes the texture.
class MirrorBackdrop {
public:
    static constexpr UINT Tile = 96;
    static constexpr UINT Extent = Tile * 3;
    // Four non-overlapping clips, including all corners. The compositor clips
    // after filtering, so enlarging the texture cannot tint transparent pixels.
    static constexpr std::array<D2D1_RECT_F, 4> Margins{{
        {0, 0, Tile, Extent}, {2 * Tile, 0, Extent, Extent},
        {Tile, 0, 2 * Tile, Tile}, {Tile, 2 * Tile, 2 * Tile, Extent}
    }};
    static D2D1_COLOR_F BaseColor(bool light) {
        return D2D1::ColorF(light ? 0xe8e9eb : 0x212224);
    }

    void SetSource(ID2D1Bitmap* bitmap, D2D1_RECT_F crop, uint64_t animationId);
    bool HasSource() const { return m_source != nullptr; }
    bool NeedsDraw() const { return m_dirty; }
    // Called inside a BeginDraw/EndDraw pair on a cleared, premultiplied target.
    HRESULT Draw(ID2D1DeviceContext* context);

private:
    HRESULT Initialize(ID2D1DeviceContext* context);
    Microsoft::WRL::ComPtr<ID2D1Bitmap> m_source;
    D2D1_RECT_F m_crop{};
    uint64_t m_animationId = 0;
    bool m_dirty = false;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> m_sample, m_blurred, m_mask;
    Microsoft::WRL::ComPtr<ID2D1Effect> m_effect;
    Microsoft::WRL::ComPtr<ID2D1BitmapBrush1> m_brush;
};

} // namespace QuickView
