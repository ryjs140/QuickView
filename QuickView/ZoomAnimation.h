#pragma once

#include <windows.h>
#include <d2d1_2.h>
#include "AppContext.h"
#include "Motion.h"

class SmoothZoomController {
public:
    explicit SmoothZoomController(AppContext& context);
    ~SmoothZoomController() = default;

    void Reset();
    RECT WindowZoomOrigin(RECT current, const POINT* anchorScreenPt);
    void Configure(HWND hwnd,
                   float sourceZoom,
                   float sourcePanX,
                   float sourcePanY,
                   float targetZoom,
                   float targetPanX,
                   float targetPanY,
                   const POINT* anchorScreenPt,
                   bool animateWindow,
                   const RECT* targetWindowRect,
                   bool interpolatePan = false);
    void SyncToLogical(float winW, float winH, bool activate);
    bool Tick(HWND hwnd);

    void ResolvePan(HWND hwnd, float zoom, float& outPanX, float& outPanY) const;
    bool IsActive() const;
    
private:
    AppContext& m_context;
    QuickView::Motion::Tween m_zoom;
    RECT m_windowOrigin{};
    bool m_interpolatePan = false;
    float m_fromX = 0, m_fromY = 0;
};

// [Barrier] RAII guard to suppress re-entrant DComp commits during programmatic window resizing
extern bool g_programmaticResize;
extern bool g_deferProgrammaticZoomResizeSync;

bool ApplyAnimatedWindowRect(HWND hwnd, const RECT& next);

struct ProgrammaticResizeScope {
    ProgrammaticResizeScope() noexcept {
        g_programmaticResize = true;
        g_deferProgrammaticZoomResizeSync = true;
    }
    ~ProgrammaticResizeScope() noexcept {
        g_programmaticResize = m_previousResize;
        g_deferProgrammaticZoomResizeSync = m_previousDefer;
    }
    ProgrammaticResizeScope(const ProgrammaticResizeScope&) = delete;
    ProgrammaticResizeScope& operator=(const ProgrammaticResizeScope&) = delete;

private:
    const bool m_previousResize = g_programmaticResize;
    const bool m_previousDefer = g_deferProgrammaticZoomResizeSync;
};
