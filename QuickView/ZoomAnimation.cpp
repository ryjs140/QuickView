#include "pch.h"
#include "ZoomAnimation.h"
#include "QuickView.h"
#include "PaneContext.h"
#include "RenderEngine.h"
#include "CompositionEngine.h"
#include "CompareController.h"
#include "GalleryOverlay.h"

extern std::atomic<uint64_t> g_currentImageId;
extern CompositionEngine* g_compEngine;
extern PaneContext g_panes[2];
extern GalleryOverlay g_gallery;

static POINT GetResolvedAnchorScreenPoint(HWND hwnd, const POINT* anchorScreenPt) {
    if (anchorScreenPt) {
        return *anchorScreenPt;
    }

    RECT rc{};
    GetClientRect(hwnd, &rc);
    POINT centerPt = { rc.right / 2, rc.bottom / 2 };
    ClientToScreen(hwnd, &centerPt);
    return centerPt;
}

extern float ComputeBaseFitScaleForVisual(const VisualState& vs, float winW, float winH);

SmoothZoomController::SmoothZoomController(AppContext& context) : m_context(context) {}

bool SmoothZoomController::IsActive() const {
    return m_context.SmoothZoom.Active;
}

void SmoothZoomController::Reset() {
    m_zoom.Stop();
    m_context.SmoothZoom.Reset();
}

RECT SmoothZoomController::WindowZoomOrigin(RECT current, const POINT* anchorScreenPt) {
    const auto& state = m_context.SmoothZoom;
    const bool sameAnchor = anchorScreenPt
        ? state.HasAnchor && state.AnchorScreenPt.x == anchorScreenPt->x && state.AnchorScreenPt.y == anchorScreenPt->y
        : !state.HasAnchor;
    // Retargeting from the last rounded HWND edges accumulates a half-pixel
    // bias at every notch. Keep the gesture origin until the pivot changes.
    if (!state.Active || !state.AnimateWindow || !sameAnchor ||
        state.ImageId != g_currentImageId.load(std::memory_order_acquire)) {
        m_windowOrigin = current;
    }
    return m_windowOrigin;
}

void SmoothZoomController::ResolvePan(HWND hwnd, float zoom, float& outPanX, float& outPanY) const {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float winW = (float)rc.right;
    const float winH = (float)rc.bottom;
    float galleryH = (g_gallery.IsPinned() && g_gallery.IsVisible()) ? g_gallery.GetVisualHeight(winH) : 0.0f;
    float effWinH = winH - galleryH;
    if (effWinH < 1.0f) effWinH = 1.0f;

    POINT anchorClient = m_context.SmoothZoom.AnchorScreenPt;
    ScreenToClient(hwnd, &anchorClient);

    const float dx = (float)anchorClient.x - winW * 0.5f;
    const float dy = (float)anchorClient.y - (winH * 0.5f + galleryH * 0.5f);
    outPanX = dx - zoom * m_context.SmoothZoom.AnchorImageX;
    outPanY = dy - zoom * m_context.SmoothZoom.AnchorImageY;

    extern VisualState GetVisualState();
    VisualState vs = GetVisualState();
    if (vs.VisualSize.width > 0.0f && vs.VisualSize.height > 0.0f) {
        const float scaledW = vs.VisualSize.width * zoom;
        const float scaledH = vs.VisualSize.height * zoom;
        const float maxPanX = (std::max)(0.0f, (scaledW - winW) * 0.5f);
        const float maxPanY = (std::max)(0.0f, (scaledH - effWinH) * 0.5f);

        if (maxPanX <= 0.5f) {
            outPanX = 0.0f;
        } else {
            outPanX = (std::clamp)(outPanX, -maxPanX, maxPanX);
        }

        if (maxPanY <= 0.5f) {
            outPanY = 0.0f;
        } else {
            outPanY = (std::clamp)(outPanY, -maxPanY, maxPanY);
        }
    }
}

void SmoothZoomController::Configure(HWND hwnd,
                                     float sourceZoom,
                                     float sourcePanX,
                                     float sourcePanY,
                                     float targetZoom,
                                     float targetPanX,
                                     float targetPanY,
                                     const POINT* anchorScreenPt,
                                     bool animateWindow,
                                     const RECT* targetWindowRect,
                                     bool interpolatePan) {
    RECT clientRc{};
    GetClientRect(hwnd, &clientRc);
    RECT windowRc{};
    GetWindowRect(hwnd, &windowRc);

    const POINT resolvedAnchorScreenPt = GetResolvedAnchorScreenPoint(hwnd, anchorScreenPt);
    POINT anchorClient = resolvedAnchorScreenPt;
    ScreenToClient(hwnd, &anchorClient);

    const float winW = (float)clientRc.right;
    const float winH = (float)clientRc.bottom;
    float galleryH = (g_gallery.IsPinned() && g_gallery.IsVisible()) ? g_gallery.GetVisualHeight(winH) : 0.0f;
    float effWinH = winH - galleryH;
    if (effWinH < 1.0f) effWinH = 1.0f;

    const float safeSourceZoom = (sourceZoom > 0.0001f) ? sourceZoom : 0.0001f;
    const float dx = (float)anchorClient.x - winW * 0.5f;
    const float dy = (float)anchorClient.y - (winH * 0.5f + galleryH * 0.5f);

    m_context.SmoothZoom.Active = true;
    m_context.SmoothZoom.ImageId = g_currentImageId.load(std::memory_order_acquire);
    m_context.SmoothZoom.AnimateWindow = animateWindow;
    m_interpolatePan = interpolatePan;
    m_fromX = sourcePanX;
    m_fromY = sourcePanY;
    m_context.SmoothZoom.ShowZoomOsd = !interpolatePan;
    m_context.SmoothZoom.HasAnchor = anchorScreenPt != nullptr;
    m_context.SmoothZoom.AnchorScreenPt = resolvedAnchorScreenPt;
    m_context.SmoothZoom.SourceWindowRect = windowRc;
    m_context.SmoothZoom.TargetWindowRect = targetWindowRect ? *targetWindowRect : windowRc;
    m_context.SmoothZoom.SourceZoom = safeSourceZoom;
    m_context.SmoothZoom.CurrentZoom = sourceZoom;
    m_context.SmoothZoom.CurrentPanX = sourcePanX;
    m_context.SmoothZoom.CurrentPanY = sourcePanY;
    m_context.SmoothZoom.TargetZoom = targetZoom;
    m_context.SmoothZoom.TargetPanX = targetPanX;
    m_context.SmoothZoom.TargetPanY = targetPanY;
    m_context.SmoothZoom.AnchorImageX = (dx - sourcePanX) / safeSourceZoom;
    m_context.SmoothZoom.AnchorImageY = (dy - sourcePanY) / safeSourceZoom;
    m_context.SmoothZoom.LastWinW = winW;
    m_context.SmoothZoom.LastWinH = effWinH;
    m_zoom.Start(sourceZoom, targetZoom, QuickView::Motion::Now(), 0.125);
}

void SmoothZoomController::SyncToLogical(float winW, float winH, bool activate) {
    if (!GetPaneContext(PaneSlot::Primary).resource || IsCompareModeActive()) {
        Reset();
        return;
    }

    extern VisualState GetVisualState();
    VisualState vs = GetVisualState();
    const float baseFit = ComputeBaseFitScaleForVisual(vs, winW, winH);
    const float targetZoom = baseFit * GetPaneContext(PaneSlot::Primary).view.Zoom;

    m_context.SmoothZoom.ImageId = g_currentImageId.load(std::memory_order_acquire);
    m_context.SmoothZoom.CurrentZoom = targetZoom;
    m_context.SmoothZoom.CurrentPanX = GetPaneContext(PaneSlot::Primary).view.PanX;
    m_context.SmoothZoom.CurrentPanY = GetPaneContext(PaneSlot::Primary).view.PanY;
    m_context.SmoothZoom.TargetZoom = targetZoom;
    m_context.SmoothZoom.TargetPanX = GetPaneContext(PaneSlot::Primary).view.PanX;
    m_context.SmoothZoom.TargetPanY = GetPaneContext(PaneSlot::Primary).view.PanY;
    m_context.SmoothZoom.LastWinW = winW;
    m_context.SmoothZoom.LastWinH = winH;
    m_zoom.Stop();
    m_context.SmoothZoom.Active = activate;
    m_context.SmoothZoom.ShowZoomOsd = false;
}

bool SmoothZoomController::Tick(HWND hwnd) {
    if (!m_context.SmoothZoom.Active || !g_compEngine || !g_compEngine->IsInitialized()) {
        return false;
    }

    RECT rc{};
    GetClientRect(hwnd, &rc);
    float winW = (float)rc.right;
    float winH = (float)rc.bottom;
    if (winW <= 0.0f || winH <= 0.0f) {
        Reset();
        return false;
    }

    float galleryH = (g_gallery.IsPinned() && g_gallery.IsVisible()) ? g_gallery.GetVisualHeight(winH) : 0.0f;
    float effWinH = winH - galleryH;
    if (effWinH < 1.0f) effWinH = 1.0f;

    const uint64_t currentImageId = g_currentImageId.load(std::memory_order_acquire);
    const bool sizeChangedUnexpectedly =
        !m_context.SmoothZoom.AnimateWindow &&
        (fabsf(m_context.SmoothZoom.LastWinW - winW) > 0.5f || fabsf(m_context.SmoothZoom.LastWinH - effWinH) > 0.5f);

    extern bool g_isInSizeMove;
    if (!GetPaneContext(PaneSlot::Primary).resource || IsCompareModeActive() || GetPaneContext(PaneSlot::Primary).view.IsDragging || g_isInSizeMove ||
        m_context.SmoothZoom.ImageId != currentImageId || sizeChangedUnexpectedly) {
        SyncToLogical(winW, effWinH, false);
        return false;
    }

    auto& state = m_context.SmoothZoom;
    state.CurrentZoom = m_zoom.Advance(QuickView::Motion::Now());

    if (state.AnimateWindow) {
        // Interpolate absolute edges from the same progress as the image. Never
        // accumulate rounded pixel steps or wait for a constrained HWND to reach
        // a rectangle outside its tracking limits.
        auto edge = [t = m_zoom.Progress()](LONG from, LONG to) {
            return std::lround(std::lerp(static_cast<double>(from), static_cast<double>(to), t));
        };
        const RECT& from = state.SourceWindowRect;
        const RECT& to = state.TargetWindowRect;
        const RECT next{edge(from.left, to.left), edge(from.top, to.top),
                        edge(from.right, to.right), edge(from.bottom, to.bottom)};
        RECT current{};
        GetWindowRect(hwnd, &current);
        if (!EqualRect(&current, &next)) {
            ProgrammaticResizeScope resizeScope;
            SetWindowPos(hwnd, nullptr, next.left, next.top, next.right - next.left, next.bottom - next.top,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS | SWP_NOREDRAW);
        }
        if (!state.Active || state.ImageId != g_currentImageId.load(std::memory_order_acquire)) return false;
        GetClientRect(hwnd, &rc);
        winW = static_cast<float>(rc.right);
        winH = static_cast<float>(rc.bottom);
        galleryH = (g_gallery.IsPinned() && g_gallery.IsVisible()) ? g_gallery.GetVisualHeight(winH) : 0.0f;
        effWinH = (std::max)(1.0f, winH - galleryH);
    }

    if (m_interpolatePan) {
        state.CurrentPanX = std::lerp(m_fromX, state.TargetPanX, m_zoom.Progress());
        state.CurrentPanY = std::lerp(m_fromY, state.TargetPanY, m_zoom.Progress());
    } else {
        ResolvePan(hwnd, state.CurrentZoom, state.CurrentPanX, state.CurrentPanY);
    }
    state.LastWinW = winW;
    state.LastWinH = effWinH;
    if (!m_zoom.Active()) {
        auto& view = GetPaneContext(PaneSlot::Primary).view;
        if (state.AnimateWindow) {
            extern VisualState GetVisualState();
            const float fit = ComputeBaseFitScaleForVisual(GetVisualState(), winW, effWinH);
            if (fit > 0.0001f) view.Zoom = state.TargetZoom / fit;
        }
        view.PanX = state.CurrentPanX;
        view.PanY = state.CurrentPanY;
        state.Active = false;
    }
    // OnPaint synchronizes the image, minimap and UI in one DComp transaction.
    return state.Active;
}
