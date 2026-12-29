#pragma once

#include "pch.h"
#include <algorithm>
#include <array>
#include <vector>

namespace PhotoSeek {

// Win32's IDC_HAND is a pointing finger. Build open and closed palms from
// the same 32-unit drawing, with the same hotspot, for each encountered DPI.
class SeekCursors {
    struct Pair { UINT size; HCURSOR open, closed; };
    std::vector<Pair> m_sizes;

    static HCURSOR Create(ID2D1Factory* factory, IWICImagingFactory* wic, UINT size, bool held) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return nullptr;
        auto line = [&](float x, float y) { sink->AddLine({x, y}); };
        auto curve = [&](float ax, float ay, float bx, float by, float x, float y) {
            sink->AddBezier(D2D1::BezierSegment({ax,ay}, {bx,by}, {x,y}));
        };
        sink->BeginFigure({11,24}, D2D1_FIGURE_BEGIN_FILLED);
        if (held) {
            curve(10,20, 5,18, 5,14);
            curve(5,12, 7,12, 9,14);
            line(9,10);
            curve(9,7.5f, 12,7, 13,9);
            curve(13,6, 17,6, 17,9);
            curve(18,7, 21,8, 21,10);
            curve(22,9, 25,9, 25,12);
            line(25,16);
        } else {
            curve(10,21, 7,19, 4,14);
            curve(2,11, 5,10, 7,12);
            line(10,15);
            line(7.5f,6.5f);
            curve(6.8f,3.6f, 10.2f,3, 11,5.8f);
            line(13.3f,12);
            line(13,4);
            curve(13,1.1f, 17,1.1f, 17,4);
            line(17.2f,11.7f);
            line(18.8f,5.2f);
            curve(19.5f,2.6f, 23,3.2f, 22.5f,6.2f);
            line(21.4f,13);
            line(24,9);
            curve(25.6f,6.9f, 28,8.6f, 27,11);
            line(25,16);
        }
        curve(25,20, 22,21, 22,24);
        line(22,25);
        curve(19,26, 14,26, 11,25);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (FAILED(sink->Close())) return nullptr;

        ComPtr<IWICBitmap> pixels;
        ComPtr<ID2D1RenderTarget> rt;
        ComPtr<ID2D1SolidColorBrush> ink;
        const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(wic->CreateBitmap(size, size, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &pixels)) ||
            FAILED(factory->CreateWicBitmapRenderTarget(pixels.Get(), props, &rt)) ||
            FAILED(rt->CreateSolidColorBrush({1,1,1,.85f}, &ink))) return nullptr;
        rt->BeginDraw();
        rt->Clear({0,0,0,0});
        const float scale = size / 32.f;
        rt->SetTransform(D2D1::Matrix3x2F::Scale(.81f, .81f, {16.f, 12.f}) *
                         D2D1::Matrix3x2F::Scale(scale, scale));
        ComPtr<ID2D1StrokeStyle> outline;
        factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
            nullptr, 0, &outline);
        rt->DrawGeometry(path.Get(), ink.Get(), 2.6f, outline.Get());
        ink->SetColor({1,1,1,1});
        rt->FillGeometry(path.Get(), ink.Get());
        ink->SetColor({.075f,.075f,.09f,1});
        rt->DrawGeometry(path.Get(), ink.Get(), 1.5f, outline.Get());
        if (held) {
            for (float x : {13.f,17.f,21.f})
                rt->DrawLine({x,9.5f}, {x,13}, ink.Get(), 1.15f, outline.Get());
            rt->DrawLine({9,14}, {11.5f,16}, ink.Get(), 1.15f, outline.Get());
        }
        if (FAILED(rt->EndDraw())) return nullptr;

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(size);
        info.bmiHeader.biHeight = -static_cast<LONG>(size);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* data = nullptr;
        HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        if (!color) return nullptr;
        HCURSOR result = nullptr;
        if (SUCCEEDED(pixels->CopyPixels(nullptr, size*4, size*size*4, static_cast<BYTE*>(data)))) {
            std::array<BYTE, 256*256/8> zero{};
            if (HBITMAP mask = CreateBitmap(size, size, 1, 1, zero.data())) {
                ICONINFO cursor{FALSE, size / 2, size * 9 / 32, mask, color};
                result = CreateIconIndirect(&cursor);
                DeleteObject(mask);
            }
        }
        DeleteObject(color);
        return result;
    }

public:
    ~SeekCursors() {
        for (const auto& c : m_sizes) {
            if (c.open) DestroyCursor(c.open);
            if (c.closed) DestroyCursor(c.closed);
        }
    }

    HCURSOR Get(HWND window, bool held, ID2D1Device* device, IWICImagingFactory* wic) {
        const UINT size = std::clamp(GetSystemMetricsForDpi(SM_CXCURSOR, GetDpiForWindow(window)), 24, 256);
        for (const auto& c : m_sizes)
            if (c.size == size) return held ? c.closed : c.open;
        if (!device || !wic) return nullptr;
        ComPtr<ID2D1Factory> factory;
        device->GetFactory(&factory);
        if (!factory) return nullptr;
        const auto& c = m_sizes.emplace_back(size, Create(factory.Get(), wic, size, false),
                                             Create(factory.Get(), wic, size, true));
        return held ? c.closed : c.open;
    }
};
} // namespace PhotoSeek
