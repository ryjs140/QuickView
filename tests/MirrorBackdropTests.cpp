#include "pch.h"
#include <gtest/gtest.h>
#include "EditState.h"
#include "MirrorBackdrop.h"

namespace {
using Microsoft::WRL::ComPtr;
using QuickView::MirrorBackdrop;

TEST(MirrorCanvas, DefaultAndLegacyModes) {
    AppConfig config;
    EXPECT_TRUE(config.IsMirrorCanvas());
    config.LoadCanvasStyle(-1, -1);
    EXPECT_TRUE(config.IsMirrorCanvas());
    for (int color = 0; color < 4; ++color) {
        config.LoadCanvasStyle(color, -1);
        EXPECT_FALSE(config.IsMirrorCanvas());
        EXPECT_EQ(color, config.CanvasColor);
    }
    for (int style = 0; style <= 3; ++style) {
        config.LoadCanvasStyle(4, style);
        EXPECT_EQ(style, config.CanvasEffectStyle);
        EXPECT_EQ(style == 3, config.IsMirrorCanvas());
    }
    for (int color = 4; color <= 6; ++color) {
        config.LoadCanvasStyle(color, -1);
        EXPECT_EQ(4, config.CanvasColor);
        EXPECT_EQ(color - 4, config.CanvasEffectStyle);
    }
}

class MirrorGpu : public testing::Test {
protected:
    static constexpr UINT n = MirrorBackdrop::Tile;
    static constexpr UINT side = MirrorBackdrop::Extent;
    const D2D1_RECT_F all = D2D1::RectF(0, 0, n, n);
    const D2D1_PIXEL_FORMAT format = D2D1::PixelFormat(
        DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    ComPtr<ID2D1DeviceContext> dc;
    ComPtr<ID2D1Bitmap1> source, output, cpu;
    MirrorBackdrop mirror;
    std::vector<UINT32> pixels = std::vector<UINT32>(side * side);

    void SetUp() override {
        ComPtr<ID3D11Device> d3d;
        ASSERT_HRESULT_SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d3d, nullptr, nullptr));
        ComPtr<IDXGIDevice> dxgi;
        ASSERT_HRESULT_SUCCEEDED(d3d.As(&dxgi));
        ComPtr<ID2D1Device> device;
        ASSERT_HRESULT_SUCCEEDED(D2D1CreateDevice(dxgi.Get(), nullptr, &device));
        ASSERT_HRESULT_SUCCEEDED(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc));
        const auto size = D2D1::SizeU(side, side);
        ASSERT_HRESULT_SUCCEEDED(dc->CreateBitmap(size, nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format), &output));
        ASSERT_HRESULT_SUCCEEDED(dc->CreateBitmap(size, nullptr, 0,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format), &cpu));
    }

    void Source(const std::vector<UINT32>& data) {
        ASSERT_HRESULT_SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(n, n), data.data(), n * 4,
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format), &source));
    }

    void Draw() {
        dc->SetTarget(output.Get());
        dc->BeginDraw();
        dc->Clear();
        const HRESULT hr = mirror.Draw(dc.Get());
        ASSERT_HRESULT_SUCCEEDED(dc->EndDraw());
        dc->SetTarget(nullptr);
        ASSERT_HRESULT_SUCCEEDED(hr);
        ASSERT_HRESULT_SUCCEEDED(cpu->CopyFromBitmap(nullptr, output.Get(), nullptr));
        D2D1_MAPPED_RECT mapped{};
        ASSERT_HRESULT_SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ, &mapped));
        for (UINT y = 0; y < side; ++y)
            std::memcpy(&pixels[y * side], mapped.bits + mapped.pitch * y, side * 4);
        ASSERT_HRESULT_SUCCEEDED(cpu->Unmap());
    }

    UINT32 Pixel(UINT x, UINT y) const { return pixels[y * side + x]; }
    UINT Alpha(UINT x, UINT y) const { return Pixel(x, y) >> 24; }
    int Red(UINT x, UINT y) const { return (Pixel(x, y) >> 16) & 255; }
    int Blue(UINT x, UINT y) const { return Pixel(x, y) & 255; }
};

TEST_F(MirrorGpu, ReflectsCorrectEdgesAndFadesToTransparent) {
    std::vector<UINT32> data(n * n);
    for (UINT y = 0; y < n; ++y)
        for (UINT x = 0; x < n; ++x)
            data[y*n+x] = (x < n/2) == (y < n/2) ? 0xffff0000 : 0xff0000ff;
    Source(data);
    mirror.SetSource(source.Get(), all, 0);
    Draw();
    const UINT a = n + n/4, b = n - n/4, c = 2*n + n/4;
    EXPECT_GT(Red(b, a), Blue(b, a) + 20);
    EXPECT_GT(Red(a, b), Blue(a, b) + 20);
    EXPECT_GT(Blue(c, a), Red(c, a) + 20);
    EXPECT_GT(Blue(a, c), Red(a, c) + 20);
    EXPECT_GT(Red(b, b), Blue(b, b) + 10);
    EXPECT_EQ(Alpha(0, a), 0u);
    EXPECT_GT(Alpha(n - 1, a), Alpha(b, a));
    EXPECT_GT(Alpha(b, a), Alpha(n/4, a));
    EXPECT_NEAR(Alpha(n - 1, a), 116, 3);
    // No change of opacity at the boundary when filtered and magnified.
    EXPECT_NEAR(Alpha(n, a), Alpha(n-1, a), 2);
}

TEST(MirrorCanvas, ClipsCoverOnlyMarginsOnce) {
    constexpr auto n = MirrorBackdrop::Tile;
    for (UINT y = 0; y < 3*n; ++y) {
        for (UINT x = 0; x < 3*n; ++x) {
            int layers = 0;
            for (const auto& clip : MirrorBackdrop::Margins) {
                if (x >= clip.left && x < clip.right && y >= clip.top && y < clip.bottom) ++layers;
            }
            const bool inside = x >= n && x < 2*n && y >= n && y < 2*n;
            ASSERT_EQ(layers, inside ? 0 : 1);
        }
    }
}

TEST_F(MirrorGpu, TracksCropAndReplacementsWithoutSamplingDiscardedPixels) {
    std::vector<UINT32> data(n * n);
    for (UINT i = 0; i < data.size(); ++i) data[i] = i % n < n/2 ? 0xffff0000 : 0xff0000ff;
    Source(data);
    const auto left = D2D1::RectF(0, 0, n/2, n);
    mirror.SetSource(source.Get(), left, 0);
    Draw();
    EXPECT_GT(Red(2*n+1, n+10), Blue(2*n+1, n+10) + 40);
    mirror.SetSource(source.Get(), left, 0);
    EXPECT_FALSE(mirror.NeedsDraw());
    mirror.SetSource(source.Get(), all, 0);
    EXPECT_TRUE(mirror.NeedsDraw());
    Draw();
    EXPECT_GT(Blue(2*n+1, n+10), Red(2*n+1, n+10) + 40);
    Source(std::vector<UINT32>(n*n, 0u));
    mirror.SetSource(source.Get(), all, 0);
    EXPECT_TRUE(mirror.NeedsDraw());
    Draw();
    EXPECT_EQ(Alpha(2*n+1, n+10), 0u);
}

TEST_F(MirrorGpu, AnimationKeepsSingleBackdropUntilNextImage) {
    Source(std::vector<UINT32>(n*n, 0xffff0000));
    mirror.SetSource(source.Get(), all, 42);
    Draw();
    Source(std::vector<UINT32>(n*n, 0xff0000ff));
    mirror.SetSource(source.Get(), all, 42);
    EXPECT_FALSE(mirror.NeedsDraw());
    mirror.SetSource(source.Get(), all, 43);
    EXPECT_TRUE(mirror.NeedsDraw());
    mirror.SetSource(nullptr, {}, 0);
    EXPECT_FALSE(mirror.HasSource());
    EXPECT_FALSE(mirror.NeedsDraw());
}
} // namespace
