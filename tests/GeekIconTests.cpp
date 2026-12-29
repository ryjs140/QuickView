#include "pch.h"
#include "gtest/gtest.h"
#include "GeekIconRenderer.h"
#include "ToolbarIcons.h"
#include "OSDState.h"
#include <array>
#include <wincodec.h>

namespace {
using QuickView::UI::GeekIconRenderer;
using Microsoft::WRL::ComPtr;

TEST(GeekIconsTest, ReusesToolbarShapesAndSeparatesCommands) {
    EXPECT_EQ(Icons::Compare, ToolbarIcons::CompareToggle);
    EXPECT_EQ(Icons::Open, ToolbarIcons::Open);
    EXPECT_EQ(Icons::Close, ToolbarIcons::ExitToolbar);
    EXPECT_EQ(Icons::Check, ToolbarIcons::Check);
    EXPECT_NE(Icons::NewWindow, Icons::Open);
    EXPECT_NE(Icons::Overlay, Icons::Eye);
    EXPECT_NE(Icons::SuperResolution, Icons::AiAction);
    EXPECT_NE(Icons::Rename, Icons::Edit);
    EXPECT_NE(Icons::SoftProof, Icons::Color);
    EXPECT_NE(Icons::SoftProof, Icons::Gamut);
}

// Exercise the actual renderer without a window, GPU or interactive desktop.
TEST(GeekIconsTest, SoftwareRasterAtMenuSize) {
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ASSERT_TRUE(SUCCEEDED(apartment) || apartment == RPC_E_CHANGED_MODE);
    struct ApartmentGuard {
        bool initialized;
        ~ApartmentGuard() { if (initialized) CoUninitialize(); }
    } guard{SUCCEEDED(apartment)};
    ComPtr<IWICImagingFactory> wic;
    ASSERT_HRESULT_SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    ComPtr<ID2D1Factory> factory;
    ASSERT_HRESULT_SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    constexpr UINT side = 36;
    ComPtr<IWICBitmap> bitmap;
    ASSERT_HRESULT_SUCCEEDED(wic->CreateBitmap(side, side, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap));
    ComPtr<ID2D1RenderTarget> target;
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    ASSERT_HRESULT_SUCCEEDED(factory->CreateWicBitmapRenderTarget(bitmap.Get(), props, &target));
    ComPtr<ID2D1SolidColorBrush> brush;
    ASSERT_HRESULT_SUCCEEDED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush));
    std::array<BYTE, side * side * 4> pixels{};
    const auto alpha = [&](UINT x, UINT y) { return pixels[(y * side + x) * 4 + 3]; };
    const auto draw = [&](Icons::IconGlyph icon, float size, float rotation = 0.0f) {
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0.0f));
        GeekIconRenderer::DrawCentered(target.Get(), icon, D2D1::RectF(0, 0, side, side), size, brush.Get(), rotation);
        ASSERT_HRESULT_SUCCEEDED(target->EndDraw());
        ASSERT_HRESULT_SUCCEEDED(bitmap->CopyPixels(nullptr, side * 4, static_cast<UINT>(pixels.size()), pixels.data()));
    };

    const Icons::IconGlyph glyphs[] = {
        Icons::Open, Icons::Delete, Icons::Copy, Icons::Link, Icons::Save,
        Icons::Transform, Icons::Flip, Icons::Eye, Icons::Compare, Icons::Close,
        Icons::Check, Icons::Chevron, Icons::ChevronLeft, Icons::ComboUp, Icons::ComboDown,
        Icons::Info, Icons::Pin, Icons::Unpin, Icons::Gallery, Icons::Camera,
        Icons::Lock, Icons::Unlock, Icons::Warning, Icons::Rename, Icons::Edit,
        Icons::OpenWith, Icons::Image, Icons::Crop, Icons::SuperResolution, Icons::AiAction,
        Icons::Explorer, Icons::Folder, Icons::Print, Icons::Undo, Icons::Color,
        Icons::SoftProof, Icons::Wallpaper, Icons::FixExt, Icons::Sort, Icons::Navigation,
        Icons::Settings, Icons::NewWindow, Icons::Overlay, Icons::RotateLeft, Icons::Visuals,
        Icons::Control, Icons::Plugins, Icons::Refresh, Icons::Advanced, Icons::Back,
        Icons::Star, Icons::Minimize, Icons::Maximize, Icons::Restore, Icons::Expand,
        Icons::Collapse, Icons::Document, Icons::Ruler, Icons::Disk, Icons::Calendar,
        Icons::Lightning, Icons::Aperture, Icons::Focus, Icons::Sun, Icons::DynamicRange,
        Icons::BitDepth, Icons::Transfer, Icons::Gamut, Icons::SunDim, Icons::Pipeline,
        Icons::Gauge, Icons::Display, Icons::GainMap, Icons::Scales, Icons::Blend,
        Icons::Bulb, Icons::Temperature, Icons::Meter, Icons::Application, Icons::FilmStrip,
        Icons::BarChart, Icons::LineChart, Icons::Terminal, Icons::ArrowRight, Icons::CheckSquare,
        Icons::Dot,
    };
    for (size_t i = 0; i < std::size(glyphs); ++i) {
        SCOPED_TRACE(i);
        ASSERT_NE(glyphs[i], nullptr);
        ASSERT_NO_FATAL_FAILURE(draw(glyphs[i], 18.0f));
        unsigned coverage = 0;
        for (UINT y = 0; y < side; ++y) {
            for (UINT x = 0; x < side; ++x) {
                const auto a = alpha(x, y);
                if (x < 9 || x >= 27 || y < 9 || y >= 27) EXPECT_EQ(a, 0);
                coverage += a;
            }
        }
        EXPECT_GT(coverage, 2u * 255);
        EXPECT_LT(coverage, 18u * 18 * 255);
    }

    // Both fields are clear. Only the insertion cursor divides them.
    ASSERT_NO_FATAL_FAILURE(draw(Icons::Rename, 18.0f));
    EXPECT_GT(alpha(16, 18), 180);
    for (UINT y = 15; y <= 20; ++y) {
        for (UINT x : {12u, 13u, 14u, 20u, 21u, 22u, 23u}) EXPECT_LT(alpha(x, y), 8);
    }
    // The contrast disc stays open on the left, filled on the right.
    ASSERT_NO_FATAL_FAILURE(draw(Icons::SoftProof, 18.0f));
    EXPECT_LT(alpha(19, 21), 20);
    EXPECT_GT(alpha(22, 21), 220);
    ASSERT_NO_FATAL_FAILURE(draw(Icons::SoftProof, 36.0f));
    EXPECT_LT(alpha(21, 25), 20);
    EXPECT_GT(alpha(26, 25), 220);
    ASSERT_NO_FATAL_FAILURE(draw(Icons::ArrowRight, 18.0f, 90.0f));
    EXPECT_GT(alpha(17, 14), 100);
    EXPECT_LT(alpha(14, 17), 40);
    ASSERT_NO_FATAL_FAILURE(draw(nullptr, 18.0f));
    for (BYTE component : pixels) EXPECT_EQ(component, 0);
}

TEST(GeekIconsTest, TransientStatusDoesNotLeakIntoTaskOrFileName) {
    OSDState osd;
    osd.Message = L"✓ sample.png";
    osd.StartTime = QuickView::Motion::Now();
    osd.Duration = 60000;
    std::wstring message;
    float progress{};
    D2D1_COLOR_F color{};
    OSDPosition position{};
    bool compare{};
    const auto active = [&] { return osd.GetActiveState(message, progress, color, position, compare); };
    EXPECT_EQ(active(), OSDMark::None);
    EXPECT_EQ(message, osd.Message);
    osd.Mark = OSDMark::Success;
    EXPECT_EQ(active(), OSDMark::Success);
    osd.Duration = 0;
    osd.PersistentTask.IsActive = true;
    osd.PersistentTask.Message = L"Progress";
    EXPECT_EQ(active(), OSDMark::None);
    EXPECT_EQ(message, osd.PersistentTask.Message);
    osd.ClearTransientFlags();
    EXPECT_EQ(osd.Mark, OSDMark::None);
}
} // namespace
