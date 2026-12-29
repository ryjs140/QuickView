#include "pch.h"
#include "UiFont.h"
#include "GeekContextMenu.h"
#include "RenderEngine.h"
#include "EditState.h"
#include "SystemInfo.h"
#include "GeekGlass.h"
#include "CompositionEngine.h"
#include "GeekIconRenderer.h"
#include "ThemePalette.h"
#include <d2d1_1.h>
#include <cmath>
#include <commctrl.h>

extern class CRenderEngine* g_pRenderEngine;

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

extern AppConfig g_config;
extern CompositionEngine* g_compEngine;
extern float g_uiScale;

// Official DWM system-backdrop constants (Win11 22H2+). Defined here so we do not
// depend on a particular SDK shipping the enum under a given name.
#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWCP_DEFAULT 0
#define DWMWCP_DONOTROUND 1
#define DWMWCP_ROUND 2
#define DWMWCP_ROUNDSMALL 3
#endif

// DWM_SYSTEMBACKDROP_TYPE values (dwmapi.h):
//   0 AUTO, 1 NONE, 2 MAINWINDOW=Mica, 3 TRANSIENTWINDOW=Acrylic, 4 TABBEDWINDOW=Mica Alt
#ifndef DWMSBT_AUTO
#define DWMSBT_AUTO 0
#define DWMSBT_NONE 1
#define DWMSBT_MAINWINDOW 2
#define DWMSBT_TRANSIENTWINDOW 3
#define DWMSBT_TABBEDWINDOW 4
#endif

namespace QuickView::UI::Menu {

// ============================================================
// DWM Undocumented Acrylic API (Win10 / fallback)
// ============================================================
enum ACCENT_STATE {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4
};
struct ACCENT_POLICY {
    int nAccentState;
    int nFlags;
    DWORD nColor;
    int nAnimationId;
};
struct WINCOMPATTRDATA {
    int nAttribute;
    PVOID pvData;
    SIZE_T cbData;
};
using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WINCOMPATTRDATA*);
static SetWindowCompositionAttributeFn GetSWCA() {
    static auto fn = reinterpret_cast<SetWindowCompositionAttributeFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    return fn;
}

// ============================================================
// Static Members
// ============================================================
std::unique_ptr<GeekContextMenu> GeekContextMenu::s_root;
ATOM GeekContextMenu::s_classAtom = 0;

// ============================================================
// Constructor / Destructor
// ============================================================
GeekContextMenu::~GeekContextMenu() {
    CloseSubmenu();
    if (m_hwnd) {
        KillTimer(m_hwnd, TIMER_FOCUS);
        HideActionTip();
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

// ============================================================
// Window Class Registration
// ============================================================
void GeekContextMenu::EnsureClassRegistered() {
    if (s_classAtom) return;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = CLASS_NAME;
    s_classAtom = RegisterClassExW(&wc);
}

bool GeekContextMenu::IsMenuWindow(HWND hwnd) {
    // WM_ACTIVATE can arrive inside DestroyWindow, after s_root was reset.
    return hwnd && s_classAtom && GetClassLongPtrW(hwnd, GCW_ATOM) == s_classAtom;
}

// ============================================================
// Backdrop type resolution
// MenuBackdropStyle: 0=Acrylic, 1=Mica, 2=Mica Alt  (matches Settings UI)
// ============================================================
int GeekContextMenu::ResolveSystemBackdropType() {
    if (!g_config.EnableGeekGlass) return DWMSBT_NONE;
    switch (g_config.MenuBackdropStyle) {
    case 1:  return DWMSBT_MAINWINDOW;      // Mica
    case 2:  return DWMSBT_TABBEDWINDOW;    // Mica Alt
    case 0:
    default: return DWMSBT_TRANSIENTWINDOW; // Acrylic — preferred for transient flyouts
    }
}

// ============================================================
// Show / DismissAll
// ============================================================
void GeekContextMenu::ShowMenu(HWND parent, int sx, int sy,
                                std::vector<ActionButton> actions,
                                std::vector<GeekMenuItem> items,
                                bool isTouch,
                                LinearWideStringPool stringCache) {
    DismissAll();
    EnsureClassRegistered();

    auto menu = std::make_unique<GeekContextMenu>();
    menu->m_parentAppHwnd = parent;
    menu->m_actions = std::move(actions);
    menu->m_items = std::move(items);
    menu->m_stringCache = std::move(stringCache);
    menu->m_isLight = IsLightThemeActive();
    menu->m_isTouch = isTouch;

    if (!menu->PreparePopup({sx, sy})) return;
    menu->RevealPopup();
    SetCapture(menu->m_hwnd);
    SetTimer(menu->m_hwnd, TIMER_FOCUS, 100, nullptr);
    s_root = std::move(menu);
}

bool GeekContextMenu::PreparePopup(POINT anchor) {
    HMONITOR monitor = m_parentMenu
        ? MonitorFromWindow(m_parentMenu->m_hwnd, MONITOR_DEFAULTTONEAREST)
        : MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return false;

    if (!m_parentMenu) {
        UINT dpiX = 96, dpiY = 96;
        using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
        static auto getDpi = reinterpret_cast<GetDpiForMonitorFn>(
            GetProcAddress(GetModuleHandleW(L"shcore.dll"), "GetDpiForMonitor"));
        if (getDpi) getDpi(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dpiX, &dpiY);
        m_monitorDpiScale = dpiX / 96.0f;
        m_scale = g_uiScale > 0.0f ? g_uiScale : m_monitorDpiScale;
    }

    const RECT& work = info.rcWork;
    CalculateLayout((work.bottom - work.top) / m_scale);
    const SIZE size = GetWindowSize();
    if (m_parentMenu) {
        // The anchor is the parent row. Line up the first child row, not the frame.
        anchor.y -= std::lround(m_bodyStartY * m_scale);
        const LONG overlap = std::lround(m_itemInset * m_scale);
        anchor.x -= overlap;
        if (anchor.x + size.cx > work.right) {
            RECT parentRect{};
            if (GetWindowRect(m_parentMenu->m_hwnd, &parentRect))
                anchor.x = parentRect.left + overlap - size.cx;
        }
    }
    const LONG x = std::max(work.left, std::min(anchor.x, work.right - size.cx));
    const LONG y = std::max(work.top, std::min(anchor.y, work.bottom - size.cy));
    const HWND owner = m_parentMenu ? m_parentMenu->m_hwnd : m_parentAppHwnd;
    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOREDIRECTIONBITMAP,
        CLASS_NAME, nullptr, WS_POPUP, x, y, size.cx, size.cy,
        owner, nullptr, GetModuleHandle(nullptr), this);
    if (!m_hwnd) return false;

    // Configure the hidden HWND first. The first visible frame must already
    // have its final position, tint, opacity and hit targets.
    ApplyWindowChrome();
    ApplyWindowRegion();
    m_backdrop = ApplyBackdrop();
    if (!CreateResources() || !RenderAndUI()) {
        if (g_compEngine) g_compEngine->DiscardPopupDevice();
        return false;
    }
    return true;
}

void GeekContextMenu::RevealPopup() {
    ArmDismissGrace();
    ShowWindow(m_hwnd, SW_SHOW);
    SetForegroundWindow(m_hwnd);
}

void GeekContextMenu::InvalidateContent() {
    if (!m_hwnd) return;
    m_contentDirty = true;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void GeekContextMenu::DismissAll(UINT cmdId) {
    if (!s_root) return;
    HWND appHwnd = s_root->m_parentAppHwnd;
    // Release capture before destroying so the host does not see a spurious CAPTURECHANGED storm.
    if (s_root->m_hwnd && GetCapture() == s_root->m_hwnd) {
        ReleaseCapture();
    }
    s_root.reset();
    if (cmdId && appHwnd) PostMessage(appHwnd, WM_COMMAND, cmdId, 0);
    // Resume any deferred tile uploads or progress bar animation paused while the menu was open.
    if (appHwnd) PostMessage(appHwnd, WM_APP + 4, 0, 0);
}

// ============================================================
// Window chrome (shadows + frame extension without killing backdrop)
// ============================================================
void GeekContextMenu::ApplyWindowChrome() {
    if (!m_hwnd) return;

    // Suppress only popup transitions, independently of viewer/toolbar animations.
    const BOOL disableTransitions = TRUE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                          &disableTransitions, sizeof(disableTransitions));
    const BOOL darkMode = !m_isLight;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));
    const bool shadowsEnabled = g_config.GlassShadowOpacity > 0.005f;
    const bool wantsBackdrop = g_config.EnableGeekGlass;

    // System backdrop and DWM drop-shadow both require the frame to be extended.
    // Never set DWMNCRP_DISABLED while a backdrop is requested — that kills Mica/Acrylic.
    if (shadowsEnabled || wantsBackdrop) {
        MARGINS margins = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(m_hwnd, &margins);
    }

    if (!shadowsEnabled && !wantsBackdrop) {
        DWORD policy = DWMNCRP_DISABLED;
        DwmSetWindowAttribute(m_hwnd, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));
    }
}

void GeekContextMenu::ApplyWindowRegion() {
    if (!m_hwnd || !SystemInfo::IsWindows11OrGreater()) return;
    DWORD preference = g_config.RoundedCorners ? DWMWCP_ROUND : DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
}

// ============================================================
// WndProc
// ============================================================
LRESULT CALLBACK GeekContextMenu::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) {
        auto cs = reinterpret_cast<CREATESTRUCT*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return 0;
    }
    auto* self = reinterpret_cast<GeekContextMenu*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMsg(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT GeekContextMenu::HandleMsg(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        ValidateRect(hwnd, nullptr);
        // The first frame is retained by DComp. Exposing an unchanged window
        // must not re-rasterize it in another part of the surface atlas.
        if (m_contentDirty) {
            m_contentDirty = false;
            RenderAndUI();
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;

    case WM_NCACTIVATE:
        // Retain the active backdrop when the focus passes to a submenu.
        return DefWindowProcW(hwnd, msg, TRUE, lp);

    case WM_MOUSEMOVE: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ClientToScreen(hwnd, &pt);
        GetRoot()->OnMouseMove(pt);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ClientToScreen(hwnd, &pt);
        GetRoot()->OnLButtonUp(pt);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ClientToScreen(hwnd, &pt);
        if (!GetRoot()->IsPointInChain(pt)) DismissAll(0);
        return 0;
    }
    case WM_CAPTURECHANGED: {
        if (ShouldSuppressDismiss()) return 0;
        HWND newCapture = reinterpret_cast<HWND>(lp);
        // Only dismiss when capture moves to a foreign window. NULL means we
        // released it ourselves during DismissAll.
        if (newCapture && !IsChainWindow(newCapture)) DismissAll(0);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            if (ShouldSuppressDismiss()) return 0;
            HWND target = reinterpret_cast<HWND>(lp);
            if (!GetRoot()->IsChainWindow(target))
                PostMessage(hwnd, WM_APP + 99, 0, 0);
        }
        return 0;
    case WM_APP + 99:
        if (!ShouldSuppressDismiss()) DismissAll(0);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_HOVER) {
            KillTimer(hwnd, TIMER_HOVER);
            ShowActionTip();
            return 0;
        }
        if (wp == TIMER_FOCUS) {
            if (ShouldSuppressDismiss()) return 0;
            // Dismiss only if a third-party window took focus.
            HWND fg = GetForegroundWindow();
            if (fg && fg != m_parentAppHwnd && !IsChainWindow(fg)) DismissAll(0);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { DismissAll(0); return 0; }
        break;
    case WM_MOUSEWHEEL: {
        const POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (m_childMenu && m_childMenu->m_hwnd) {
            RECT childRc;
            GetWindowRect(m_childMenu->m_hwnd, &childRc);
            if (PtInRect(&childRc, pt)) {
                return m_childMenu->HandleMsg(m_childMenu->m_hwnd, msg, wp, lp);
            }
        }

        if (m_totalBodyH <= m_maxBodyH) return 0;
        CloseSubmenu();
        short delta = static_cast<short>(HIWORD(wp));
        m_scrollOffset -= static_cast<float>(delta) / 120.0f * ITEM_H * 3.0f;
        float maxScroll = std::max(0.0f, m_totalBodyH - m_maxBodyH);
        if (m_scrollOffset > maxScroll) m_scrollOffset = maxScroll;
        if (m_scrollOffset < 0) m_scrollOffset = 0;
        InvalidateContent();
        return 0;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        m_hwnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ============================================================
// DWM Backdrop (Mica / Mica Alt / Acrylic)
// ============================================================
GeekContextMenu::Backdrop GeekContextMenu::ApplyBackdrop() {
    if (!m_hwnd) return Backdrop::Solid;

    const bool isWin11 = SystemInfo::IsWindows11OrGreater();
    if (isWin11 && g_config.EnableGeekGlass) {
        int backdrop = ResolveSystemBackdropType();
        HRESULT hr = DwmSetWindowAttribute(m_hwnd, DWMWA_SYSTEMBACKDROP_TYPE,
                                           &backdrop, sizeof(backdrop));
        if (SUCCEEDED(hr) && backdrop != DWMSBT_NONE) {
            return backdrop == DWMSBT_TRANSIENTWINDOW ? Backdrop::Acrylic : Backdrop::Mica;
        }
        // Fall through to SWCA if system backdrop is unavailable (pre-22H2).
    }

    // Win10 / fallback: undocumented acrylic via SetWindowCompositionAttribute.
    // Works on non-layered WS_EX_NOREDIRECTIONBITMAP popups when content has alpha.
    if (g_config.EnableGeekGlass) {
        auto fn = GetSWCA();
        if (fn) {
            ACCENT_POLICY accent = {};
            accent.nAccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND;
            // GradientColor is ABGR: low alpha keeps blur dominant, tint subtle.
            accent.nColor = m_isLight ? 0x0AF0F0F0 : 0x0A101018;
            accent.nFlags = 0;
            WINCOMPATTRDATA data = {};
            data.nAttribute = 19; // WCA_ACCENT_POLICY
            data.pvData = &accent;
            data.cbData = sizeof(accent);
            if (fn(m_hwnd, &data)) return Backdrop::Acrylic;

            // Last resort: classic blur-behind.
            accent.nAccentState = ACCENT_ENABLE_BLURBEHIND;
            if (fn(m_hwnd, &data)) return Backdrop::Acrylic;
        }
    } else if (isWin11) {
        int none = DWMSBT_NONE;
        DwmSetWindowAttribute(m_hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &none, sizeof(none));
    }

    return Backdrop::Solid;
}

// ============================================================
// D2D / DComp Resources
// ============================================================
bool GeekContextMenu::CreateResources() {
    if (!g_compEngine || !g_pRenderEngine) return false;
    ID2D1Device* d2dDevice = g_compEngine->GetD2DDevice();
    IDWriteFactory* fonts = g_pRenderEngine->GetDWriteFactory();
    m_dcompDevice = g_compEngine->GetPopupDevice();
    if (!d2dDevice || !fonts || !m_dcompDevice) return false;

    if (FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_d2dContext)))
        return false;
    m_d2dContext->SetDpi(96.0f * m_scale, 96.0f * m_scale);
    m_d2dContext->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    const SIZE size = GetWindowSize();
    if (FAILED(m_dcompDevice->CreateTargetForHwnd(m_hwnd, TRUE, &m_dcompTarget)) ||
        FAILED(m_dcompDevice->CreateVisual(&m_dcompVisual)) ||
        FAILED(m_dcompTarget->SetRoot(m_dcompVisual.Get())) ||
        FAILED(m_dcompDevice->CreateSurface(size.cx, size.cy, DXGI_FORMAT_B8G8R8A8_UNORM,
                                             DXGI_ALPHA_MODE_PREMULTIPLIED, &m_dcompSurface)) ||
        FAILED(m_dcompVisual->SetContent(m_dcompSurface.Get()))) return false;

    const wchar_t* family = UiFont::Family(SystemInfo::IsWindows11OrGreater() ? L"Segoe UI Variable Small" : L"Segoe UI");
    if (FAILED(fonts->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                       DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"", &m_itemFont)) ||
        FAILED(fonts->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                       DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"", &m_shortcutFont))) return false;
    m_itemFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    m_itemFont->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    m_shortcutFont->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    m_shortcutFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);

    const bool L = m_isLight;
    m_d2dContext->CreateSolidColorBrush(D2D1::ColorF(0.92f, 0.22f, 0.20f), &m_dangerTextBrush);
    m_d2dContext->CreateSolidColorBrush(D2D1::ColorF(0.85f, 0.15f, 0.10f, 0.25f), &m_dangerBrush);
    m_d2dContext->CreateSolidColorBrush(
        D2D1::ColorF(L ? 0.35f : 0.75f, L ? 0.40f : 0.75f, L ? 0.48f : 0.75f), &m_dimBrush);
    m_d2dContext->CreateSolidColorBrush(
        D2D1::ColorF(L ? 0.55f : 0.40f, L ? 0.55f : 0.40f, L ? 0.57f : 0.42f), &m_disabledBrush);
    m_d2dContext->CreateSolidColorBrush(
        L ? D2D1::ColorF(0, 0, 0, 0.12f) : D2D1::ColorF(1, 1, 1, 0.10f), &m_sepBrush);

    const auto& tp = QuickView::UI::Theme::GetThemePalette();
    D2D1_COLOR_F accentClr = tp.accentText;
    D2D1_COLOR_F textClr = tp.text;

    m_d2dContext->CreateSolidColorBrush(accentClr, &m_accentBrush);
    m_d2dContext->CreateSolidColorBrush(textClr, &m_textBrush);

    D2D1_COLOR_F hoverClr = tp.accentFill;
    hoverClr.a = L ? 0.12f : 0.15f;
    m_d2dContext->CreateSolidColorBrush(hoverClr, &m_hoverBrush);

    m_d2dContext->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, L ? 0.55f : 0.14f), &m_bevelLightBrush);
    m_d2dContext->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, L ? 0.22f : 0.40f), &m_bevelDarkBrush);
    return m_textBrush && m_dimBrush && m_disabledBrush && m_hoverBrush &&
           m_dangerBrush && m_dangerTextBrush && m_accentBrush && m_sepBrush;
}

// ============================================================
// Layout (all coordinates in DIPs)
// ============================================================
void GeekContextMenu::CalculateLayout(float workAreaHeight) {
    float touchFactor = m_isTouch ? 1.2f : 1.0f;
    float itemH = ITEM_H * touchFactor;
    m_menuW = MENU_WIDTH;
    // The highlight already leaves ROW_PAD_Y above and below its hit target.
    // Give all four edges the same optical inset, including the last root row.
    m_itemInset = std::round(ITEM_INSET * std::min(m_scale, m_monitorDpiScale)) / m_scale;
    m_bottomPad = std::max(0.0f, m_itemInset - ROW_PAD_Y);
    m_bodyStartY = m_bottomPad;
    if (!m_actions.empty()) {
        const float bottom = ACTION_TOP + ACTION_BUTTON_H * touchFactor;
        m_bodyStartY = bottom + SEP_H;
        const float bw = (m_menuW - 2 * ACTION_INSET) / static_cast<float>(m_actions.size());
        for (int i = 0; i < static_cast<int>(m_actions.size()); ++i) {
            m_actions[i].hitRect = D2D1::RectF(ACTION_INSET + i * bw, ACTION_TOP,
                                               ACTION_INSET + (i + 1) * bw, bottom);
        }
    }

    float y = 0.0f;
    for (auto& item : m_items) {
        float h = (item.type == MenuItemType::Separator) ? SEP_H : itemH;
        item.hitRect = D2D1::RectF(0, y, m_menuW, y + h);
        y += h;
    }
    m_totalBodyH = y;

    // Use full work area height with safety margin for root menu.
    // For cascading submenus, cap height gracefully so large item lists (like soft proofing profiles)
    // remain scrollable instead of stretching across the entire monitor.
    const float nonBodyH = m_bodyStartY + m_bottomPad;
    constexpr float SCREEN_MARGIN = 8.0f;
    float maxAvailableTotalH = std::max(100.0f, workAreaHeight - SCREEN_MARGIN * 2.0f);
    if (m_parentMenu != nullptr) {
        constexpr float MAX_SUBMENU_ITEMS = 16.0f;
        float submenuMaxH = itemH * MAX_SUBMENU_ITEMS + 2 * SCROLL_BAND;
        float screenCapH = workAreaHeight * 0.70f;
        maxAvailableTotalH = (std::min)(maxAvailableTotalH, (std::min)(submenuMaxH, screenCapH));
    }
    const float calculatedMaxBodyH = std::max(0.0f, maxAvailableTotalH - nonBodyH);

    // Provide 4.0 DIP slack to avoid subpixel rounding triggering scroll on high-DPI displays.
    constexpr float TOLERANCE_SLACK = 4.0f;
    if (m_totalBodyH <= calculatedMaxBodyH + TOLERANCE_SLACK) {
        m_maxBodyH = m_totalBodyH;
        m_scrollOffset = 0.0f;
    } else {
        // Reserve space for the chevrons only when the list actually scrolls.
        m_bodyStartY = (m_actions.empty() ? 0.0f : m_bodyStartY) + SCROLL_BAND;
        m_bottomPad = SCROLL_BAND;
        m_maxBodyH = std::max(0.0f, maxAvailableTotalH - m_bodyStartY - m_bottomPad);
        float maxScroll = std::max(0.0f, m_totalBodyH - m_maxBodyH);
        if (m_scrollOffset > maxScroll) m_scrollOffset = maxScroll;
        if (m_scrollOffset < 0.0f) m_scrollOffset = 0.0f;
    }
}

SIZE GeekContextMenu::GetWindowSize() const {
    float bodyH = std::min(m_totalBodyH, m_maxBodyH);
    float totalH = m_bodyStartY + bodyH + m_bottomPad;
    return { static_cast<LONG>(std::ceil(m_menuW * m_scale)),
             static_cast<LONG>(std::ceil(totalH * m_scale)) };
}

// ============================================================
// Paint helpers
// ============================================================
void GeekContextMenu::RenderActionRow() {
    if (m_actions.empty()) return;
    constexpr float icoSz = ICON_SIZE;
    if (m_sepBrush) {
        // Align the hairline to a single physical pixel at fractional UI scales.
        const float lineY = m_actions.front().hitRect.bottom + SEP_H * 0.5f;
        const float y = (std::floor(lineY * m_scale) + 0.5f) / m_scale;
        m_d2dContext->DrawLine(D2D1::Point2F(ICON_LEFT, y),
            D2D1::Point2F(m_menuW - ICON_LEFT, y), m_sepBrush.Get(), 1.0f / m_scale);
    }

    for (int i = 0; i < static_cast<int>(m_actions.size()); ++i) {
        const auto& btn = m_actions[i];
        const auto& r = btn.hitRect;
        const float cx = (r.left + r.right) * 0.5f;
        const bool hovered = i == m_hoverAction && btn.isEnabled;
        if (hovered) {
            // Keep the full cell clickable while highlighting only the icon.
            const float half = std::min(r.right - r.left, r.bottom - r.top) * 0.5f;
            const auto bounds = D2D1::RectF(cx - half, r.top, cx + half, r.bottom);
            const float radius = std::max(0.0f, PanelRadiusDIP() - m_itemInset);
            m_d2dContext->FillRoundedRectangle(D2D1::RoundedRect(bounds, radius, radius),
                                                m_hoverBrush.Get());
        }

        float iconY = (r.top + r.bottom - icoSz) / 2;
        D2D1_RECT_F iconR = D2D1::RectF(cx - icoSz / 2, iconY, cx + icoSz / 2, iconY + icoSz);

        ID2D1Brush* iconBrush = btn.isEnabled ? m_textBrush.Get() : m_disabledBrush.Get();
        if (btn.isDanger && hovered) iconBrush = m_dangerTextBrush.Get();

        if (btn.iconGlyph) {
            GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), *btn.iconGlyph, iconR, iconBrush);
        }
    }
}

void GeekContextMenu::RenderItems() {
    float bodyH = std::min(m_totalBodyH, m_maxBodyH);
    D2D1_RECT_F clipR = D2D1::RectF(0, m_bodyStartY, m_menuW, m_bodyStartY + bodyH);
    m_d2dContext->PushAxisAlignedClip(clipR, D2D1_ANTIALIAS_MODE_ALIASED);

    D2D1_MATRIX_3X2_F oldXform;
    m_d2dContext->GetTransform(&oldXform);

    D2D1_MATRIX_3X2_F transform =
        D2D1::Matrix3x2F::Translation(0, m_bodyStartY - m_scrollOffset) * oldXform;
    m_d2dContext->SetTransform(transform);

    for (int i = 0; i < static_cast<int>(m_items.size()); i++) {
        const auto& item = m_items[i];
        if (item.hitRect.bottom < m_scrollOffset) continue;
        if (item.hitRect.top > m_scrollOffset + bodyH) continue;

        if (item.type == MenuItemType::Separator) {
            float cy = (item.hitRect.top + item.hitRect.bottom) / 2.0f;
            RenderSeparator(cy);
        } else {
            RenderItem(item, i);
        }
    }

    m_d2dContext->SetTransform(oldXform);
    m_d2dContext->PopAxisAlignedClip();

    RenderScrollIndicators();
}

void GeekContextMenu::RenderScrollIndicators() {
    if (m_totalBodyH <= m_maxBodyH) return;

    constexpr float indicatorSize = 10.0f;
    constexpr float arrowEdgePad = (SCROLL_BAND - indicatorSize) / 2;

    if (m_scrollOffset > 0.1f) {
        float top = m_bodyStartY - SCROLL_BAND + arrowEdgePad;
        D2D1_RECT_F upR = D2D1::RectF(m_menuW / 2 - indicatorSize / 2, top,
                                     m_menuW / 2 + indicatorSize / 2, top + indicatorSize);
        GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), GeekIcons::ChevronVector, upR, m_accentBrush.Get(), 270.0f);
    }

    if (m_scrollOffset < m_totalBodyH - m_maxBodyH - 0.1f) {
        float windowH = GetWindowSize().cy / m_scale;
        D2D1_RECT_F downR = D2D1::RectF(m_menuW / 2 - indicatorSize / 2, windowH - arrowEdgePad - indicatorSize,
                                       m_menuW / 2 + indicatorSize / 2, windowH - arrowEdgePad);
        GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), GeekIcons::ChevronVector, downR, m_accentBrush.Get(), 90.0f);
    }
}

void GeekContextMenu::RenderItem(const GeekMenuItem& item, int index) {
    D2D1_RECT_F r = item.hitRect;
    float rh = r.bottom - r.top;

    if (index == m_hoverItem && item.isEnabled) {
        const auto hr = D2D1::RectF(r.left + m_itemInset, r.top + ROW_PAD_Y,
                                    r.right - m_itemInset, r.bottom - ROW_PAD_Y);
        const float radius = std::max(0.0f, PanelRadiusDIP() - m_itemInset);
        const auto rr = D2D1::RoundedRect(hr, radius, radius);
        if (item.isDanger)
            m_d2dContext->FillRoundedRectangle(rr, m_dangerBrush.Get());
        else
            m_d2dContext->FillRoundedRectangle(rr, m_hoverBrush.Get());
    }

    ID2D1SolidColorBrush* tb = item.isEnabled ? m_textBrush.Get() : m_disabledBrush.Get();
    if (item.isDanger && item.isEnabled) tb = m_dangerTextBrush.Get();

    if ((item.type == MenuItemType::CheckBox || item.type == MenuItemType::Submenu) && item.isChecked) {
        D2D1_RECT_F checkR = D2D1::RectF(r.left + ICON_LEFT - 2, r.top + (rh - ICON_SIZE) / 2,
                                           r.left + ICON_LEFT + ICON_SIZE - 2, r.top + (rh + ICON_SIZE) / 2);
        GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), GeekIcons::CheckVector, checkR, m_accentBrush.Get());
    }

    if (item.iconGlyph && !((item.type == MenuItemType::CheckBox || item.type == MenuItemType::Submenu) && item.isChecked)) {
        float iconScale = 1.0f;
        if (item.iconGlyph == GeekIcons::Exit) {
            iconScale = 0.84f;
        }
        const float iconW = ICON_SIZE * iconScale;
        const float iconX = r.left + ICON_LEFT + (ICON_SIZE - iconW) * 0.5f;
        D2D1_RECT_F iconR = D2D1::RectF(iconX, r.top + (rh - iconW) / 2,
                                          iconX + iconW, r.top + (rh + iconW) / 2);
        GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), *item.iconGlyph, iconR, tb);
    }

    if (item.text) {
        // Keep the baseline in menu coordinates at fractional DPI. DComp may
        // supply a different atlas origin on every hover or scroll update.
        const wchar_t* tab = wcschr(item.text, L'\t');
        const auto labelLength = static_cast<UINT32>(tab ? tab - item.text : wcslen(item.text));
        const auto label = D2D1::RectF(r.left + TEXT_LEFT, r.top, r.right - TEXT_RIGHT - 24, r.bottom);
        m_d2dContext->DrawText(item.text, labelLength, m_itemFont.Get(), label, tb,
                               D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);

        const wchar_t* shortcut = tab ? tab + 1 : item.shortcut;
        if (shortcut && *shortcut) {
            const auto bounds = D2D1::RectF(r.right - TEXT_RIGHT - 90, r.top, r.right - TEXT_RIGHT, r.bottom);
            m_d2dContext->DrawText(shortcut, static_cast<UINT32>(wcslen(shortcut)),
                                   m_shortcutFont.Get(), bounds, m_dimBrush.Get(),
                                   D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
        }
    }

    if (item.type == MenuItemType::Submenu) {
        D2D1_RECT_F chevR = D2D1::RectF(r.right - TEXT_RIGHT - 2, r.top + (rh - 8) / 2,
                                          r.right - TEXT_RIGHT + 6, r.top + (rh + 8) / 2);
        GeekIconRenderer::DrawVectorIcon(m_d2dContext.Get(), GeekIcons::ChevronVector, chevR, m_dimBrush.Get());
    }
}

void GeekContextMenu::RenderSeparator(float y) {
    if (m_sepBrush) {
        m_d2dContext->DrawLine(D2D1::Point2F(ICON_LEFT + ICON_SIZE + 6, y),
                       D2D1::Point2F(m_menuW - 14, y), m_sepBrush.Get(), 1.0f);
    }
}

float GeekContextMenu::PanelRadiusDIP() const {
    if (!SystemInfo::IsWindows11OrGreater() || !g_config.RoundedCorners) return 0.0f;
    // Round the painted panel and border while retaining native DWM shadow and backdrop.
    const float physicalRadius = CORNER_R * m_monitorDpiScale;
    return (m_scale > 0.0f) ? (physicalRadius / m_scale) : CORNER_R;
}

void GeekContextMenu::RenderBevel(D2D1_SIZE_F sz) {
    const float cr = PanelRadiusDIP();
    // Outer contrast border stays visible on bright/white images and Mica backdrops
    if (m_bevelDarkBrush) {
        const float outerCr = std::max(0.0f, cr - 0.5f);
        D2D1_ROUNDED_RECT outerRR = D2D1::RoundedRect(
            D2D1::RectF(0.5f, 0.5f, sz.width - 0.5f, sz.height - 0.5f), outerCr, outerCr);
        m_d2dContext->DrawRoundedRectangle(outerRR, m_bevelDarkBrush.Get(), 1.0f);
    }
    if (m_bevelLightBrush) {
        const float innerCr = std::max(0.0f, cr - 1.5f);
        D2D1_ROUNDED_RECT innerRR = D2D1::RoundedRect(
            D2D1::RectF(1.5f, 1.5f, sz.width - 1.5f, sz.height - 1.5f), innerCr, innerCr);
        m_d2dContext->DrawRoundedRectangle(innerRR, m_bevelLightBrush.Get(), 1.0f);
    }
}

// ============================================================
// Hit Testing
// ============================================================
int GeekContextMenu::HitTestAction(float lx, float ly) const {
    for (int i = 0; i < static_cast<int>(m_actions.size()); i++) {
        const auto& r = m_actions[i].hitRect;
        if (lx >= r.left && lx < r.right && ly >= r.top && ly < r.bottom) return i;
    }
    return -1;
}

int GeekContextMenu::HitTestItem(float lx, float ly) const {
    if (ly < m_bodyStartY || ly > m_bodyStartY + std::min(m_totalBodyH, m_maxBodyH)) return -1;
    float bodyLy = ly - m_bodyStartY + m_scrollOffset;
    for (int i = 0; i < static_cast<int>(m_items.size()); i++) {
        const auto& r = m_items[i].hitRect;
        if (m_items[i].type == MenuItemType::Separator) continue;
        if (lx >= r.left && lx < r.right && bodyLy >= r.top && bodyLy < r.bottom) return i;
    }
    return -1;
}

// ============================================================
// Mouse Handling
// ============================================================
void GeekContextMenu::HideActionTip() {
    KillTimer(m_hwnd, TIMER_HOVER);
    if (m_actionTip) {
        DestroyWindow(m_actionTip);
        m_actionTip = nullptr;
    }
}

void GeekContextMenu::ShowActionTip() {
    if (m_hoverAction < 0 || m_actionTip) return;
    const auto& button = m_actions[m_hoverAction];
    if (!button.label || !*button.label) return;

    // The menu captures the mouse, so a standard subclassed tooltip won't
    // see normal mouse tracking. Create the tracking tip only on dwell.
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    if (!InitCommonControlsEx(&controls)) return;
    m_actionTip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW,
        nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        0, 0, 0, 0, m_hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!m_actionTip) return;

    TTTOOLINFOW tool{};
    tool.cbSize = sizeof(tool);
    tool.hwnd = m_hwnd;
    tool.uFlags = TTF_TRACK | TTF_ABSOLUTE | TTF_CENTERTIP;
    tool.uId = 1;
    std::wstring label(button.label, wcscspn(button.label, L"\t"));
    tool.lpszText = label.data();
    if (!SendMessageW(m_actionTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool))) {
        HideActionTip();
        return;
    }
    const auto& r = button.hitRect;
    POINT pt{static_cast<LONG>((r.left + r.right) * m_scale / 2),
             static_cast<LONG>((r.bottom + 3) * m_scale)};
    ClientToScreen(m_hwnd, &pt);
    SendMessageW(m_actionTip, TTM_TRACKPOSITION, 0, MAKELPARAM(pt.x, pt.y));
    SendMessageW(m_actionTip, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&tool));
}

void GeekContextMenu::OnMouseMove(POINT screenPt) {
    if (m_childMenu && m_childMenu->m_hwnd) {
        RECT childRc;
        GetWindowRect(m_childMenu->m_hwnd, &childRc);
        if (PtInRect(&childRc, screenPt)) {
            POINT local = screenPt;
            ScreenToClient(m_childMenu->m_hwnd, &local);
            float lx = static_cast<float>(local.x) / m_scale;
            float ly = static_cast<float>(local.y) / m_scale;
            int oldHover = m_childMenu->m_hoverItem;
            m_childMenu->m_hoverAction = -1;
            m_childMenu->m_hoverItem = m_childMenu->HitTestItem(lx, ly);
            if (m_childMenu->m_hoverItem != oldHover)
                m_childMenu->InvalidateContent();
            return;
        }
    }

    if (!m_hwnd) return;
    RECT selfRc;
    GetWindowRect(m_hwnd, &selfRc);
    if (!PtInRect(&selfRc, screenPt)) {
        if (m_hoverAction != -1 || m_hoverItem != -1) {
            HideActionTip();
            m_hoverAction = -1; m_hoverItem = -1;
            InvalidateContent();
        }
        return;
    }

    POINT local = screenPt;
    ScreenToClient(m_hwnd, &local);
    float lx = static_cast<float>(local.x) / m_scale;
    float ly = static_cast<float>(local.y) / m_scale;

    int oldAction = m_hoverAction;
    int oldItem = m_hoverItem;

    m_hoverAction = HitTestAction(lx, ly);
    m_hoverItem = (m_hoverAction >= 0) ? -1 : HitTestItem(lx, ly);

    if (m_hoverAction != oldAction) {
        HideActionTip();
        if (m_hoverAction >= 0) {
            CloseSubmenu();
            if (!m_isTouch) SetTimer(m_hwnd, TIMER_HOVER, 500, nullptr);
        }
    }
    if (m_hoverAction != oldAction || m_hoverItem != oldItem) {
        InvalidateContent();

        if (m_hoverItem >= 0 && m_hoverItem < static_cast<int>(m_items.size())) {
            if (m_items[m_hoverItem].type == MenuItemType::Submenu) {
                if (m_hoverItem != m_submenuIdx)
                    OpenSubmenu(m_hoverItem);
            } else {
                if (m_submenuIdx >= 0) CloseSubmenu();
            }
        }
    }
}

void GeekContextMenu::OnLButtonUp(POINT screenPt) {
    if (m_childMenu && m_childMenu->m_hwnd) {
        RECT childRc;
        GetWindowRect(m_childMenu->m_hwnd, &childRc);
        if (PtInRect(&childRc, screenPt)) {
            m_childMenu->OnLButtonUp(screenPt);
            return;
        }
    }

    RECT selfRc;
    GetWindowRect(m_hwnd, &selfRc);
    if (!PtInRect(&selfRc, screenPt)) {
        DismissAll(0);
        return;
    }

    POINT local = screenPt;
    ScreenToClient(m_hwnd, &local);
    float lx = static_cast<float>(local.x) / m_scale;
    float ly = static_cast<float>(local.y) / m_scale;

    int ai = HitTestAction(lx, ly);
    if (ai >= 0 && ai < static_cast<int>(m_actions.size()) && m_actions[ai].isEnabled) {
        DismissAll(m_actions[ai].commandId);
        return;
    }

    int ii = HitTestItem(lx, ly);
    if (ii >= 0 && ii < static_cast<int>(m_items.size())) {
        const auto& item = m_items[ii];
        if (!item.isEnabled) return;
        if (item.type == MenuItemType::Submenu) { OpenSubmenu(ii); return; }
        DismissAll(item.commandId);
    }
}

// ============================================================
// Submenu Management
// ============================================================
void GeekContextMenu::OpenSubmenu(int index) {
    if (index < 0 || index >= static_cast<int>(m_items.size())) return;
    if (m_submenuIdx == index && m_childMenu) return;
    CloseSubmenu();

    RECT selfRc;
    GetWindowRect(m_hwnd, &selfRc);
    auto& item = m_items[index];
    if (item.populateSubmenu) {
        item.populateSubmenu(item.submenu, m_stringCache);
        item.populateSubmenu = {};
    }
    auto sub = std::make_unique<GeekContextMenu>();
    sub->m_parentAppHwnd = m_parentAppHwnd;
    sub->m_parentMenu = this;
    sub->m_items = item.submenu;
    sub->m_isLight = m_isLight;
    sub->m_isTouch = m_isTouch;
    sub->m_scale = m_scale;
    sub->m_monitorDpiScale = m_monitorDpiScale;

    const float rowTop = m_bodyStartY + item.hitRect.top - m_scrollOffset;
    const LONG y = selfRc.top + std::lround(rowTop * m_scale);
    if (!sub->PreparePopup({selfRc.right, y})) return;
    m_submenuIdx = index;
    m_childMenu = std::move(sub);
    GetRoot()->ArmDismissGrace();
    m_childMenu->RevealPopup();
}

void GeekContextMenu::CloseSubmenu() {
    if (m_childMenu) {
        if (m_hwnd && IsWindow(m_hwnd) && GetForegroundWindow() == m_childMenu->m_hwnd) {
            SetForegroundWindow(m_hwnd);
        }
        m_childMenu.reset();
    }
    m_submenuIdx = -1;
}

// ============================================================
// Focus Chain
// ============================================================
bool GeekContextMenu::IsChainWindow(HWND hwnd) const {
    if (m_hwnd == hwnd) return true;
    if (m_childMenu) return m_childMenu->IsChainWindow(hwnd);
    return false;
}

bool GeekContextMenu::IsPointInChain(POINT screenPt) const {
    if (m_hwnd) {
        RECT rc; GetWindowRect(m_hwnd, &rc);
        if (PtInRect(&rc, screenPt)) return true;
    }
    if (m_childMenu) return m_childMenu->IsPointInChain(screenPt);
    return false;
}

GeekContextMenu* GeekContextMenu::GetRoot() {
    GeekContextMenu* r = this;
    while (r->m_parentMenu) r = r->m_parentMenu;
    return r;
}

void GeekContextMenu::ArmDismissGrace() {
    m_suppressDismissUntil =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(DISMISS_GRACE_MS);
}

bool GeekContextMenu::ShouldSuppressDismiss() const {
    return std::chrono::steady_clock::now() < m_suppressDismissUntil;
}

// ============================================================
// Unified render path (DComp surface + DWM backdrop underneath)
// ============================================================
bool GeekContextMenu::RenderAndUI() {
    if (!m_d2dContext || !m_hwnd || !m_dcompSurface || !m_dcompDevice)
        return false;

    RECT rc{};
    if (!GetClientRect(m_hwnd, &rc)) return false;
    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;
    if (width <= 0 || height <= 0)
        return false;

    ComPtr<IDXGISurface> dxgiSurface;
    POINT offset = {};
    HRESULT hr = m_dcompSurface->BeginDraw(nullptr, IID_PPV_ARGS(&dxgiSurface), &offset);
    if (FAILED(hr)) return false;

    ComPtr<ID2D1Bitmap1> targetBitmap;
    auto bitmapProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    hr = m_d2dContext->CreateBitmapFromDxgiSurface(dxgiSurface.Get(), &bitmapProps, &targetBitmap);
    if (FAILED(hr)) {
        m_dcompSurface->EndDraw();
        return false;
    }

    // BeginDraw offset is in pixels; our context is DIP-scaled → convert.
    const float dipOx = static_cast<float>(offset.x) / m_scale;
    const float dipOy = static_cast<float>(offset.y) / m_scale;
    const float dipW = static_cast<float>(width) / m_scale;
    const float dipH = static_cast<float>(height) / m_scale;

    m_d2dContext->SetTarget(targetBitmap.Get());
    m_d2dContext->BeginDraw();
    m_d2dContext->SetTransform(D2D1::Matrix3x2F::Translation(dipOx, dipOy));
    // The returned DXGI bitmap can be a larger atlas shared by several popups.
    // Limit both Clear and the bevel to this window's update rectangle.
    const auto bounds = D2D1::RectF(0, 0, dipW, dipH);
    m_d2dContext->PushAxisAlignedClip(bounds, D2D1_ANTIALIAS_MODE_ALIASED);
    float opacity = 1.0f;
    if (m_backdrop != Backdrop::Solid) {
        m_d2dContext->Clear(D2D1::ColorF(0, 0, 0, 0.0f));
        auto config = GeekGlass::GetGlobalThemeConfig();
        // Acrylic already supplies blur. Composite the menu tint over the global
        // frost instead of multiplying two opacities (65% * 15% was only 9.75%).
        // Mica supplies its own tint. DWM supplies the shadow for all materials.
        const float density = std::clamp(g_config.GlassMenusOpacity / 100.0f, 0.0f, 1.0f);
        const float frost = std::clamp(config.tintAlpha, 0.0f, 1.0f);
        opacity = m_backdrop == Backdrop::Acrylic ? frost + (1.0f - frost) * density : 0.0f;
        config.opacity = opacity;
        config.tintAlpha = 1.0f;
        config.shadowOpacity = 0.0f;
        config.strokeWeight = 0.0f; // RenderBevel owns the two aligned edge strokes.
        config.panelBounds = bounds;
        config.cornerRadius = PanelRadiusDIP();
        config.track = GeekGlass::RenderTrack::TrackB_DWM;
        m_glassEngine.DrawGeekGlassPanel(m_d2dContext.Get(), config);
    } else {
        // Glass disabled or unsupported: never leave the text over the raw image.
        auto solid = Theme::GetThemePalette().panelBg;
        solid.a = 1.0f;
        m_d2dContext->Clear(solid);
    }

    if (m_bevelLightBrush) m_bevelLightBrush->SetOpacity(std::max(m_isLight ? 0.45f : 0.70f, opacity));

    RenderActionRow();
    RenderItems();
    RenderBevel(D2D1::SizeF(dipW, dipH));
    m_d2dContext->PopAxisAlignedClip();

    const HRESULT draw = m_d2dContext->EndDraw();
    m_d2dContext->SetTarget(nullptr);
    const HRESULT surface = m_dcompSurface->EndDraw();
    return SUCCEEDED(draw) && SUCCEEDED(surface) && SUCCEEDED(m_dcompDevice->Commit());
}

} // namespace QuickView::UI::Menu

