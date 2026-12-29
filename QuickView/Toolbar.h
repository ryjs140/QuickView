#pragma once
#include "Motion.h"
#include "ToolbarMotion.h"
#include "pch.h"
#include <vector>
#include <string>
#include <cstdint>
#include "GeekGlass.h"
#include "GeekIconLibrary.h"
#include "PhotoSeek.h"

// IDs for button actions
enum class ToolbarButtonID {
    None,
    Prev, Next, 
    RotateL, RotateR, FlipH, 
    LockSize, Gallery, 
    Exif, RawToggle, FixExtension,
    GamutWarning,
    Pin,
    CompareToggle,
    CompareOpen,
    CompareSwap,
    CompareLayout,
    CompareInfo,
    CompareRawToggle,
    CompareDelete,
    CompareZoomIn,
    CompareZoomOut,
    CompareSyncZoom,
    CompareSyncPan,
    CompareSave,
    CompareExit,
    // Animation mode
    AnimPlayPause,
    AnimPrevFrame,
    AnimNextFrame,
    AnimDirtyRect,
    AnimSpeedUp,
    AnimSpeedDown,
    // Overlay (Tracing) mode
    OverlayAlphaUp,
    OverlayAlphaDown,
    OverlayPassthrough,
    OverlayExit,
    // Slideshow mode
    SlideshowImmersiveToggle,
    SlideshowExit,
    // Crop mode
    CropCopy,
    CropApply,
    CropSave,
    CropCancel
};

struct ToolbarButton {
    ToolbarButtonID id;
    GeekIcons::IconGlyph iconGlyph;  // Pointer to vector icon data
    D2D1_RECT_F rect;       // Runtime layout rect
    bool isEnabled = true;
    bool isToggled = false; // For Lock/Exif/Raw
    bool isWarning = false; // For FixExtension
    bool isPaired = false;  // [RAW+JPEG Pairing] RawToggle switches a pair
    QuickView::Motion::ToolbarSpring hover{};
};

// Responsive hide: a group of buttons hidden together at the same priority level
struct ResponsiveHideGroup {
    ToolbarButtonID ids[4]{}; // Up to 4 buttons per group, None-terminated
};

class Toolbar {
public:
    Toolbar();
    ~Toolbar();

    void Init(ID2D1RenderTarget* pRT);
    int PhotoPreviewIndex() const { return IsSeekingPhoto() ? m_seekIndex : m_photoHover; }
    bool PreviewEntering() const { return m_railHover.Target() && m_railHover.Value() < .35f; }
    bool HasPreview() const { return IsSeekingPhoto() || m_railHover.Value() > 0.f; }
    bool OnPhotoPreviewWheel(float x, float y, int delta, float& percent);
    bool OnFrameWheel(float x, float y, int delta, int& steps);
    bool ShowsFrameCounter() const {
        return IsVisible() && m_animMode && m_totalFrames > 1 && m_animProgressRect.right > m_animProgressRect.left;
    }
    bool HitsFrameCounter(float x, float y) const;
    bool HitsPhotoTrack(float x, float y) const;
    bool BeginFrameSeek(float x, float y);
    bool UpdateFrameSeek(float x);
    bool EndPhotoPreviewResize() { return m_previewWheel.Reset(); }
    bool BeginPhotoSeek(float x, float y);
    bool UpdatePhotoSeek(float x);
    bool RequestImmediateSeekPaint() { return m_seekPaint.RequestImmediate(); }
    int EndPhotoSeek();
    bool IsSeekingPhoto() const { return m_seekCount > 0; }

    void UpdateLayout(float winW, float winH);
    void Render(ID2D1RenderTarget* pRT, float controlWidth);
    void SetUIScale(float scale);
    // Interaction
    bool OnMouseMove(float x, float y);
    bool OnClick(float x, float y, ToolbarButtonID& outId);
    bool HitTest(float x, float y); // New method to check if point is on toolbar
    float FrameSeekProgress() const { return m_animSeekHoverProgress; }
    
    bool IsVisible() const { return m_fade.Value() > 0.0f; }
    bool GetTargetVisible() const { return m_fade.Target(); }
    bool IsAnimating() const {
        return m_fade.Active() || m_railHover.Active() || m_photoContent.Active() || m_seekPaint.Active() ||
               std::any_of(m_buttons.begin(), m_buttons.end(), [](const auto& btn) { return btn.hover.Active(); });
    }
    bool IsInteractable() const {
        return !m_windowTooNarrow && (GetTargetVisible() || m_fade.Value() >= 0.15f);
    }
    void SetVisible(bool visible, bool immediate = false);
    void HideImmediately() { ClearPhotoHover(); m_fade.Snap(false); }
    void RefreshSystemMotion();
    bool IsPinned() const { return m_isPinned; }
    void TogglePin() { m_isPinned = !m_isPinned; }
    void SetPinned(bool pinned) { m_isPinned = pinned; }
    void SetSafeBottomInset(float insetPixels) {
        m_safeBottomInset = insetPixels > 0.0f ? insetPixels : 0.0f;
    }
    float GetSafeBottomInset() const { return m_safeBottomInset; }
    bool IsPointInTriggerZone(float x, float y, float winW, float winH, bool expanded) const;
    D2D1_RECT_F GetBounds() const { return m_bgRect.rect; }

    // Returns true when the fade, hover or latest drag position needs painting.
    bool UpdateAnimation();

    // State Setters
    void SetLockState(bool locked);
    void SetExifState(bool open);
    void SetRawState(bool isRaw, bool isFullDecode, bool isPaired = false);
    void SetExtensionWarning(bool hasMismatch);
    void SetGamutWarningAvailable(bool available);
    void SetGamutWarningActive(bool active);
    void SetCompareMode(bool enabled);
    bool IsCompareMode() const { return m_compareMode; }
    void SetComicMode(bool enabled) { m_comicMode = enabled; }
    bool IsComicMode() const { return m_comicMode; }
    void SetCompareSyncStates(bool syncZoom, bool syncPan);
    void SetCompareInfoState(bool active);
    void SetCompareRawState(bool anyRaw, bool selectedIsRaw, bool isFullDecode);
    void SetCompareAnimState(bool hasAnim, bool playing);
    float GetCompareZoomStepPercent() const { return m_compareZoomStepPercent; }
    float GetOverlayZoomStepPercent() const { return m_compareZoomStepPercent; }
    
    // [v10.5] Animation Mode
    void SetAnimationMode(bool enabled, bool playing = true, bool dirtyRect = false, bool supportsDirtyRect = true);
    bool IsAnimationMode() const { return m_animMode; }
    void SetSlideshowMode(bool enabled, bool playing = true);
    bool IsSlideshowMode() const { return m_slideshowMode; }
    void SetAnimProgress(float progress) { m_animProgress = progress; }
    void SetAnimFrameCount(uint32_t totalFrames) { m_totalFrames = totalFrames; }
    float GetAnimSpeedMult() const { return m_animSpeedMult; }
    void SetAnimSpeedMult(float mult) { m_animSpeedMult = mult; }
    void EndFrameSeek() { m_isDraggingProgress = false; m_animProgressHover = false; }

    // [Overlay Mode]
    void SetOverlayMode(bool enabled);
    bool IsOverlayMode() const { return m_overlayMode; }
    void SetOverlayAlpha(BYTE alpha) { m_overlayAlphaPercent = (int)(alpha * 100.0f / 255.0f + 0.5f); }

    // [Crop Mode]
    void SetCropMode(bool enabled);
    bool IsCropMode() const { return m_cropMode; }
    
    // [Phase 3] Get minimum required width for toolbar
    float GetMinWidth() const { return m_minRequiredWidth > 0.0f ? m_minRequiredWidth : (PADDING_X * 2 + 8 * BUTTON_SIZE + 7 * GAP) * m_uiScale; }
    bool IsWindowTooNarrow() const { return m_windowTooNarrow; }

    // [Geek Glass] Data Injection
    void SetGeekGlassData(ID2D1CommandList* list, const D2D1_MATRIX_3X2_F& transform) {
        m_bgCmdList = list;
        m_bgTransform = transform;
    }

private:
    // Layout Constants
    const float BUTTON_SIZE = 48.0f;
    const float COMPACT_BUTTON_SIZE = 32.0f;
    const float GAP = 6.0f;
    const float PADDING_X = 10.0f;
    const float PADDING_Y = 4.0f;
    const float BOTTOM_MARGIN = 48.0f; // Gap from window bottom

    // Animation
    float m_uiScale = 1.0f;
    float m_uiFontScale = 0.0f;
    float m_safeBottomInset = 0.0f;
    QuickView::Motion::ToolbarSpring m_fade;
    bool m_systemMotion = true;
    bool m_highContrast = false;
    bool MotionEnabled() const;
    float LiftOffset() const {
        return QuickView::Motion::ToolbarSpring::Lift * m_uiScale * (1.f - m_fade.Value());
    }
    bool m_isPinned = false;
    bool m_windowTooNarrow = false; // True only when even the last-priority buttons can't fit
    uint64_t m_responsiveHiddenSet = 0; // Bitmask of ToolbarButtonID values hidden by responsive layout
    bool m_compareMode = false;
    bool m_compareHasAnim = false;
    bool m_comicMode = false;
    bool m_animMode = false;
    bool m_slideshowMode = false;
    bool m_animPlaying = true;
    bool m_overlayMode = false;
    bool m_cropMode = false;
    bool m_animDirtyRect = false;
    int  m_overlayAlphaPercent = 50;
    float m_animProgress = 0.0f;
    uint32_t m_totalFrames = 0;
    float m_animSpeedMult = 1.0f;
    float m_minRequiredWidth = 0.0f;
    float m_compareZoomStepPercent = 0.5f;
    
    D2D1_ROUNDED_RECT m_bgRect = {};
    std::vector<ToolbarButton> m_buttons;
    D2D1_RECT_F m_compareStepRect = {};
    D2D1_RECT_F m_compareStepUpRect = {};
    D2D1_RECT_F m_compareStepDownRect = {};
    bool m_compareStepHover = false;

    bool m_compareStepUpHover = false;
    bool m_compareStepDownHover = false;
    
    // [v10.5] Animation speed capsule rects
    D2D1_RECT_F m_animSpeedRect = {};
    D2D1_RECT_F m_animSpeedUpRect = {};
    D2D1_RECT_F m_animSpeedDownRect = {};
    bool m_animSpeedHover = false;
    bool m_animSpeedUpHover = false;
    bool m_animSpeedDownHover = false;
    
    D2D1_RECT_F m_photoTrack = {};
    PhotoSeek::PreviewWheel m_previewWheel;
    int m_fadingPhoto = -1;
    void ClearPhotoHover() {
        m_photoHover = m_fadingPhoto = -1;
        m_previewWheel.Reset();
        m_railHover.Snap(false);
        m_photoContent = {};
    }
    QuickView::Motion::ToolbarSpring m_railHover;
    QuickView::Motion::PreviewContent m_photoContent;
    PhotoSeek::DragPaint m_seekPaint;
    ComPtr<ID2D1PathGeometry> m_railGeometry;
    ComPtr<ID2D1LinearGradientBrush> m_railInk, m_railLight;
    uint64_t m_railColorKey = UINT64_MAX;
    void DrawPhotoRail(ID2D1RenderTarget* rt, float x, const PhotoSeek::Rail& rail,
                       PhotoSeek::LightPosition light, float hover);
    void DrawPanel(ID2D1RenderTarget* rt, QuickView::UI::GeekGlass::GeekGlassEngine& glass,
                   D2D1_ROUNDED_RECT panel);
    void DrawPhotoPreview(ID2D1RenderTarget* rt, const PhotoSeek::PreviewLayout& frame,
                          ID2D1Bitmap* bitmap, int preview, int count, float opacity);
    int m_photoHover = -1;
    int m_seekCount = 0;
    int m_seekIndex = -1;
    PhotoSeek::RailPointer m_railPointer;
    bool m_multiplePhotos = false;
    float m_layoutWidth = 0, m_layoutHeight = 0;

    // GIF frame counter, separate from the directory rail.
    D2D1_RECT_F m_animProgressRect = {};
    bool m_compactFrameCounter = false;
    int m_frameWheelRemainder = 0;
    bool m_animProgressHover = false;
    bool m_isDraggingProgress = false;
    float m_animSeekHoverProgress = 0.0f;
    
    // Resources
    ComPtr<ID2D1SolidColorBrush> m_brushBg;
    ComPtr<ID2D1SolidColorBrush> m_brushIcon;
    ComPtr<ID2D1SolidColorBrush> m_brushIconActive;
    ComPtr<ID2D1SolidColorBrush> m_brushIconDisabled;
    ComPtr<ID2D1SolidColorBrush> m_brushWarning;
    ComPtr<ID2D1SolidColorBrush> m_brushHover;
    ComPtr<ID2D1SolidColorBrush> m_brushWork;
    
    ComPtr<IDWriteTextFormat> m_textFormatUI;
    ComPtr<IDWriteFactory> m_dwriteFactory; // Need factory to create format
    
    // Geek Glass properties
    QuickView::UI::GeekGlass::GeekGlassEngine m_geekGlass;
    QuickView::UI::GeekGlass::GeekGlassEngine m_previewGlass;
    ComPtr<ID2D1BitmapBrush> m_previewBrush;
    ComPtr<ID2D1Layer> m_previewLayer, m_toolbarLayer;
    void DrawTooltip(ID2D1RenderTarget* rt);
    ID2D1CommandList* m_bgCmdList = nullptr;
    D2D1_MATRIX_3X2_F m_bgTransform = D2D1::Matrix3x2F::Identity();

    void CreateResources(ID2D1RenderTarget* pRT);
};
