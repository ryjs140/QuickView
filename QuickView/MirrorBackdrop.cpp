#include "MirrorBackdrop.h"
#include <cmath>

namespace QuickView {

void MirrorBackdrop::SetSource(ID2D1Bitmap* bitmap, D2D1_RECT_F crop, uint64_t animationId) {
    if (!bitmap || crop.right <= crop.left || crop.bottom <= crop.top) {
        m_source.Reset();
        m_dirty = false;
        m_animationId = 0;
        return;
    }

    // An animation keeps its first visible reflection. Never queue work for
    // intermediate frames or retain an extra full-size frame between swaps.
    const bool sameImage = m_source && animationId == m_animationId &&
                           (animationId != 0 || bitmap == m_source.Get());
    if (!sameImage || crop.left != m_crop.left || crop.top != m_crop.top ||
        crop.right != m_crop.right || crop.bottom != m_crop.bottom) {
        m_dirty = true;
    }
    m_source = bitmap;
    m_crop = crop;
    m_animationId = animationId;
}

HRESULT MirrorBackdrop::Initialize(ID2D1DeviceContext* context) {
    using Microsoft::WRL::ComPtr;
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    const auto size = D2D1::SizeU(Tile, Tile);
    HRESULT hr = context->CreateBitmap(size, nullptr, 0, props, &m_sample);
    if (FAILED(hr)) return hr;
    hr = context->CreateBitmap(size, nullptr, 0, props, &m_blurred);
    if (FAILED(hr)) return hr;

    // Mirror *before* blurring as well as when extending the result. This
    // prevents transparent black from darkening the first pixels at an edge.
    ComPtr<ID2D1Effect> border, blur;
    hr = context->CreateEffect(CLSID_D2D1Border, &border);
    if (FAILED(hr)) return hr;
    border->SetInput(0, m_sample.Get());
    border->SetValue(D2D1_BORDER_PROP_EDGE_MODE_X, D2D1_BORDER_EDGE_MODE_MIRROR);
    border->SetValue(D2D1_BORDER_PROP_EDGE_MODE_Y, D2D1_BORDER_EDGE_MODE_MIRROR);
    hr = context->CreateEffect(CLSID_D2D1GaussianBlur, &blur);
    if (FAILED(hr)) return hr;
    blur->SetInputEffect(0, border.Get());
    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, 0.08f * Tile);
    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION, D2D1_GAUSSIANBLUR_OPTIMIZATION_SPEED);
    hr = context->CreateEffect(CLSID_D2D1Saturation, &m_effect);
    if (FAILED(hr)) return hr;
    m_effect->SetInputEffect(0, blur.Get());
    m_effect->SetValue(D2D1_SATURATION_PROP_SATURATION, 0.66f);

    // Keep the falloff continuous across each clip boundary. The compositor
    // only shows the margins, even where the original is transparent.
    std::array<BYTE, Extent * Extent> alpha{};
    auto distance = [](UINT i) {
        return std::max(0.0f, std::abs(i + 0.5f - 1.5f * Tile) / Tile - 0.5f);
    };
    for (UINT y = 0; y < Extent; ++y) {
        for (UINT x = 0; x < Extent; ++x) {
            const float dx = distance(x), dy = distance(y);
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 1.0f) {
                alpha[y * Extent + x] = static_cast<BYTE>(255.0f * 0.46f * (1 - d) * std::sqrt(1 - d) + 0.5f);
            }
        }
    }
    const auto maskProps = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    hr = context->CreateBitmap(D2D1::SizeU(Extent, Extent), alpha.data(), Extent, maskProps, &m_mask);
    if (FAILED(hr)) return hr;
    const auto brushProps = D2D1::BitmapBrushProperties1(
        D2D1_EXTEND_MODE_MIRROR, D2D1_EXTEND_MODE_MIRROR, D2D1_INTERPOLATION_MODE_LINEAR);
    const auto transform = D2D1::BrushProperties(1.0f, D2D1::Matrix3x2F::Translation(Tile, Tile));
    return context->CreateBitmapBrush(m_blurred.Get(), &brushProps, &transform, &m_brush);
}

HRESULT MirrorBackdrop::Draw(ID2D1DeviceContext* context) {
    if (!context || !m_source) return E_INVALIDARG;
    m_dirty = false;
    if (!m_brush) {
        const HRESULT hr = Initialize(context);
        if (FAILED(hr)) return hr;
    }

    Microsoft::WRL::ComPtr<ID2D1Image> output;
    context->GetTarget(&output);
    D2D1_MATRIX_3X2_F offset;
    context->GetTransform(&offset);
    const auto aa = context->GetAntialiasMode();
    context->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    const auto rect = D2D1::RectF(0, 0, Tile, Tile);
    context->SetTarget(m_sample.Get());
    context->Clear();
    context->DrawBitmap(m_source.Get(), &rect, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, &m_crop);
    context->SetTarget(m_blurred.Get());
    context->Clear();
    context->DrawImage(m_effect.Get(), nullptr, &rect);

    context->SetTarget(output.Get());
    context->SetTransform(offset);
    const auto outer = D2D1::RectF(0, 0, Extent, Extent);
    context->FillOpacityMask(m_mask.Get(), m_brush.Get(), &outer, &outer);
    context->SetAntialiasMode(aa);
    return S_OK;
}

} // namespace QuickView
