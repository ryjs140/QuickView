#pragma once
#include "pch.h"
#include "GeekIconLibrary.h"

namespace QuickView::UI {

class GeekIconRenderer {
public:
    static void DrawVectorIcon(
        ID2D1RenderTarget* dc,
        const GeekIcons::VectorIcon& icon,
        const D2D1_RECT_F& rect,
        ID2D1Brush* brush,
        float rotationAngle = 0.0f
    );

    // Fit one square inside a non-square hit target, without stretching the path.
    static void DrawCentered(ID2D1RenderTarget* dc, GeekIcons::IconGlyph icon,
                             const D2D1_RECT_F& bounds, float side,
                             ID2D1Brush* brush, float rotationAngle = 0.0f);

    static void DrawLogo(
        ID2D1RenderTarget* dc,
        const D2D1_RECT_F& rect
    );
};

} // namespace QuickView::UI
