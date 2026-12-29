#include "pch.h"
#include "UiFont.h"
#include "Toolbar.h"
#include "PhotoSeek.h"
#include "RailMaterial.h"
#include "ToolbarStyle.h"
#include "ToolbarIcons.h"
#include <algorithm>
#include <cmath>
#include "AppStrings.h"
#include "EditState.h"
#include "PaneContext.h"
#include "AppContext.h"
#include "GeekIconRenderer.h"
#include "FileNavigator.h"
#include "GalleryOverlay.h"
#include "SettingsOverlay.h"
#include "HelpOverlay.h"
#include "ThemePalette.h"

using QuickView::UI::GeekIconRenderer;
using QuickView::Motion::ToolbarSpring;
namespace ToolbarStyle = QuickView::UI::ToolbarStyle;

extern AppConfig g_config;
extern FileNavigator& g_navigator;
extern ComPtr<ID2D1Bitmap> LookupPhotoPreview(int index, ID2D1RenderTarget* rt);

Toolbar::Toolbar() {
  // Define Buttons — each uses a pointer to vector icon data
  m_buttons = {
      {ToolbarButtonID::Prev, ToolbarIcons::ChevronLeft, {}, true},
      {ToolbarButtonID::Next, ToolbarIcons::Chevron, {}, true},
      {ToolbarButtonID::RotateL, ToolbarIcons::Transform, {}, true},
      {ToolbarButtonID::RotateR, ToolbarIcons::Transform, {}, true},
      {ToolbarButtonID::FlipH, ToolbarIcons::Flip, {}, true},

      {ToolbarButtonID::LockSize, ToolbarIcons::Lock, {}, true, false},
      {ToolbarButtonID::Gallery, ToolbarIcons::Gallery, {}, true},

      {ToolbarButtonID::Exif, ToolbarIcons::Info, {}, true, false},
      {ToolbarButtonID::RawToggle, ToolbarIcons::Raw, {}, false, false},
      {ToolbarButtonID::FixExtension, ToolbarIcons::Warning, {}, false, false, false},
      {ToolbarButtonID::GamutWarning, ToolbarIcons::Warning, {}, false, false},

      {ToolbarButtonID::CompareToggle, ToolbarIcons::CompareToggle, {}, true, false},

      // Compare mode buttons (hidden in normal mode)
      {ToolbarButtonID::CompareOpen, ToolbarIcons::Open, {}, true, false},
      {ToolbarButtonID::CompareSwap, ToolbarIcons::Swap, {}, true, false},
      {ToolbarButtonID::CompareLayout, ToolbarIcons::Layout, {}, true, false},
      {ToolbarButtonID::CompareInfo, ToolbarIcons::Info, {}, true, false},
      {ToolbarButtonID::CompareRawToggle, ToolbarIcons::Raw, {}, false, false},
      {ToolbarButtonID::CompareDelete, ToolbarIcons::Delete, {}, true, false},
      {ToolbarButtonID::CompareZoomIn, ToolbarIcons::ZoomIn, {}, true, false},
      {ToolbarButtonID::CompareZoomOut, ToolbarIcons::ZoomOut, {}, true, false},
      {ToolbarButtonID::CompareSyncZoom, ToolbarIcons::Link, {}, true, true},
      {ToolbarButtonID::CompareSyncPan, ToolbarIcons::Pan, {}, true, true},
      {ToolbarButtonID::CompareSave, ToolbarIcons::Save, {}, true, false},
      // Animation mode buttons (hidden in normal mode; AnimPlayPause also used in Compare mode)
      {ToolbarButtonID::AnimPrevFrame, ToolbarIcons::SkipBack, {}, true, false},
      {ToolbarButtonID::AnimPlayPause, ToolbarIcons::Play, {}, true, false},
      {ToolbarButtonID::AnimNextFrame, ToolbarIcons::SkipFwd, {}, true, false},
      {ToolbarButtonID::AnimDirtyRect, ToolbarIcons::Diagnostic, {}, true, false},
      {ToolbarButtonID::CompareExit, ToolbarIcons::ExitToolbar, {}, true, false},
      // Overlay mode buttons (hidden in normal mode)
      {ToolbarButtonID::OverlayAlphaUp,     ToolbarIcons::ComboUp,    {}, true, false},
      {ToolbarButtonID::OverlayAlphaDown,   ToolbarIcons::ComboDown,  {}, true, false},
      {ToolbarButtonID::OverlayPassthrough, ToolbarIcons::Passthrough,{}, true, false},
      {ToolbarButtonID::OverlayExit,        ToolbarIcons::ExitToolbar,  {}, true, false},
      // Slideshow mode buttons
      {ToolbarButtonID::SlideshowImmersiveToggle, ToolbarIcons::Eye, {}, true, false},
      {ToolbarButtonID::SlideshowExit,            ToolbarIcons::ExitToolbar, {}, true, false},
      // Crop mode buttons
      {ToolbarButtonID::CropCopy,   ToolbarIcons::Copy,        {}, true, false},
      {ToolbarButtonID::CropSave,   ToolbarIcons::Save,        {}, true, false},
      {ToolbarButtonID::CropApply,  ToolbarIcons::Check,       {}, true, false},
      {ToolbarButtonID::CropCancel, ToolbarIcons::ExitToolbar, {}, true, false},
      // Pin at the very end
      {ToolbarButtonID::Pin, ToolbarIcons::Pin, {}, true, false},
  };
}

Toolbar::~Toolbar() {}

void Toolbar::SetUIScale(float scale) {
  if (scale < 0.75f)
    scale = 0.75f;
  if (scale > 4.0f)
    scale = 4.0f;
  if (fabsf(m_uiScale - scale) < 0.001f)
    return;
  m_uiScale = scale;
  m_railGeometry.Reset();
  m_textFormatUI.Reset();
}

void Toolbar::CreateResources(ID2D1RenderTarget *pRT) {
  if (!m_brushBg) {
    pRT->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f),
                               &m_brushBg); // Master placeholder
    pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f),
                               &m_brushIcon);
    pRT->CreateSolidColorBrush(QuickView::UI::Theme::GetThemePalette().accentText,
                               &m_brushIconActive); // Active accent color
    pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.3f),
                               &m_brushIconDisabled);
    pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 0.3f, 0.3f, 1.0f),
                               &m_brushWarning); // Red for warning
    pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.1f),
                               &m_brushHover); // Hover highlight
    pRT->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f),
                               &m_brushWork);  // Reusable working brush

    // Font
    DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown **>(m_dwriteFactory.GetAddressOf()));
  }

  if (!m_dwriteFactory)
    return;
  if (m_textFormatUI &&
      fabsf(m_uiFontScale - m_uiScale) < 0.001f)
    return;

  m_textFormatUI.Reset();
  m_dwriteFactory->CreateTextFormat(
      UiFont::Family(), NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, 11.5f * m_uiScale, AppStrings::g.CurrentLocale,
      &m_textFormatUI);
  if (m_textFormatUI) {
    m_textFormatUI->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    m_textFormatUI->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    m_uiFontScale = m_uiScale;
  }
}

void Toolbar::Init(ID2D1RenderTarget *pRT) { CreateResources(pRT); }

void Toolbar::UpdateLayout(float winW, float winH) {
  // Skip layout if window has no valid size yet
  if (winW <= 0 || winH <= 0)
    return;

  const float effectiveBottom = winH - (std::max)(0.0f, m_safeBottomInset);
  // Preserve the 152-DIP minimum GIF layout, including space for the
  // thumbnail above the rail. Grow to the full toolbar when space permits.
  const float room = std::clamp((effectiveBottom / m_uiScale - 152.f) / 96.f, 0.f, 1.f);
  float buttonSize = std::lerp(COMPACT_BUTTON_SIZE, BUTTON_SIZE, room) * m_uiScale;
  const bool photoMode = g_navigator.Count() > 1 && !m_compareMode && !m_overlayMode &&
      !m_cropMode && !m_slideshowMode;
  float gap = (photoMode ? 2.0f : GAP) * m_uiScale;
  float buttonWidth = buttonSize;
  const float padX = PADDING_X * m_uiScale;
  const float padY = (photoMode ? PhotoSeek::HitBelow : PADDING_Y) * m_uiScale;
  const float bottomMargin = std::lerp(24.f, BOTTOM_MARGIN, room) * m_uiScale;

  auto isCompareButton = [](ToolbarButtonID id) {
    switch (id) {
    case ToolbarButtonID::CompareOpen:
    case ToolbarButtonID::CompareSwap:
    case ToolbarButtonID::CompareLayout:
    case ToolbarButtonID::CompareInfo:
    case ToolbarButtonID::CompareDelete:
    case ToolbarButtonID::CompareZoomIn:
    case ToolbarButtonID::CompareZoomOut:
    case ToolbarButtonID::CompareSyncZoom:
    case ToolbarButtonID::CompareSyncPan:
    case ToolbarButtonID::CompareRawToggle:
    case ToolbarButtonID::CompareSave:
    case ToolbarButtonID::CompareExit:
      return true;
    default:
      return false;
    }
  };
  auto isAlwaysVisible = [](ToolbarButtonID id) {
    return id == ToolbarButtonID::Pin;
  };

  auto isOverlayButton = [](ToolbarButtonID id) {
    return id == ToolbarButtonID::OverlayAlphaUp ||
           id == ToolbarButtonID::OverlayAlphaDown ||
           id == ToolbarButtonID::OverlayPassthrough ||
           id == ToolbarButtonID::OverlayExit;
  };

  auto isAnimButton = [](ToolbarButtonID id) {
    if (id == ToolbarButtonID::AnimPlayPause ||
        id == ToolbarButtonID::AnimPrevFrame ||
        id == ToolbarButtonID::AnimNextFrame ||
        id == ToolbarButtonID::AnimDirtyRect) {
        return true;
    }
    return false;
  };

  auto isCropButton = [](ToolbarButtonID id) {
    return id == ToolbarButtonID::RotateL ||
           id == ToolbarButtonID::RotateR ||
           id == ToolbarButtonID::FlipH ||
           id == ToolbarButtonID::CropCopy ||
           id == ToolbarButtonID::CropSave ||
           id == ToolbarButtonID::CropApply ||
           id == ToolbarButtonID::CropCancel;
  };

  [[maybe_unused]] auto isNormalButton = [&](ToolbarButtonID id) {
    return !isCompareButton(id) && id != ToolbarButtonID::AnimPlayPause && id != ToolbarButtonID::AnimPrevFrame && id != ToolbarButtonID::AnimNextFrame && id != ToolbarButtonID::AnimDirtyRect && !isAlwaysVisible(id);
  };

  // --- Responsive Hide Priority Tables (per mode) ---
  // Each table lists groups of buttons to hide in order of decreasing priority.
  // The LAST group in each table is the "core" group — if it can't fit, hide the entire toolbar.
  static constexpr ResponsiveHideGroup kCropHideOrder[] = {
      {ToolbarButtonID::FlipH},
      {ToolbarButtonID::RotateL, ToolbarButtonID::RotateR},
      {ToolbarButtonID::CropCopy},
      {ToolbarButtonID::CropSave},
      {ToolbarButtonID::CropApply, ToolbarButtonID::CropCancel},
  };
  static constexpr ResponsiveHideGroup kNormalHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::FlipH},
      {ToolbarButtonID::LockSize},
      {ToolbarButtonID::Gallery},
      {ToolbarButtonID::CompareToggle},
      {ToolbarButtonID::Exif},
      {ToolbarButtonID::RotateL, ToolbarButtonID::RotateR},
      {ToolbarButtonID::Prev, ToolbarButtonID::Next},  // Core — hide => hide toolbar
  };
  static constexpr ResponsiveHideGroup kCompareHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::CompareOpen},
      {ToolbarButtonID::CompareSwap},
      {ToolbarButtonID::CompareDelete},
      {ToolbarButtonID::CompareRawToggle},
      {ToolbarButtonID::AnimPlayPause},
      {ToolbarButtonID::CompareZoomIn, ToolbarButtonID::CompareZoomOut},  // Zoom capsule group
      {ToolbarButtonID::CompareInfo},
      {ToolbarButtonID::CompareSyncPan},
      {ToolbarButtonID::CompareSyncZoom},
      {ToolbarButtonID::CompareLayout},
      {ToolbarButtonID::CompareSave},
      {ToolbarButtonID::CompareExit},  // Core
  };
  static constexpr ResponsiveHideGroup kAnimHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::LockSize},
      {ToolbarButtonID::Exif},
      {ToolbarButtonID::AnimDirtyRect},
      {ToolbarButtonID::Prev, ToolbarButtonID::Next},
      // AnimSpeed capsule hides when AnimNextFrame is hidden (they are visually adjacent)
      {ToolbarButtonID::AnimPrevFrame, ToolbarButtonID::AnimNextFrame},
      {ToolbarButtonID::AnimPlayPause},  // Core
  };
  static constexpr ResponsiveHideGroup kComicHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::LockSize},
      {ToolbarButtonID::Gallery},
      {ToolbarButtonID::CompareToggle},
      {ToolbarButtonID::Exif},
      {ToolbarButtonID::Prev, ToolbarButtonID::Next},  // Core
  };
  // Overlay mode: minimal buttons, less likely to overflow but still covered
  static constexpr ResponsiveHideGroup kOverlayHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::LockSize},
      {ToolbarButtonID::CompareZoomIn, ToolbarButtonID::CompareZoomOut},
      {ToolbarButtonID::OverlayPassthrough},
      {ToolbarButtonID::OverlayAlphaUp, ToolbarButtonID::OverlayAlphaDown},
      {ToolbarButtonID::OverlayExit},  // Core
  };

  static constexpr ResponsiveHideGroup kSlideshowHideOrder[] = {
      {ToolbarButtonID::Pin},
      {ToolbarButtonID::Exif},
      {ToolbarButtonID::Gallery},
      {ToolbarButtonID::SlideshowImmersiveToggle},
      {ToolbarButtonID::AnimPrevFrame, ToolbarButtonID::AnimNextFrame},
      {ToolbarButtonID::AnimPlayPause},
      {ToolbarButtonID::SlideshowExit},  // Core
  };

  // Select the appropriate hide table for the current mode
  const ResponsiveHideGroup* hideOrder = kNormalHideOrder;
  int hideOrderCount = (int)std::size(kNormalHideOrder);
  if (m_cropMode) {
      hideOrder = kCropHideOrder;
      hideOrderCount = (int)std::size(kCropHideOrder);
  } else if (m_overlayMode) {
      hideOrder = kOverlayHideOrder;
      hideOrderCount = (int)std::size(kOverlayHideOrder);
  } else if (m_slideshowMode) {
      hideOrder = kSlideshowHideOrder;
      hideOrderCount = (int)std::size(kSlideshowHideOrder);
  } else if (m_compareMode) {
      hideOrder = kCompareHideOrder;
      hideOrderCount = (int)std::size(kCompareHideOrder);
  } else if (m_animMode) {
      hideOrder = kAnimHideOrder;
      hideOrderCount = (int)std::size(kAnimHideOrder);
  } else if (m_comicMode) {
      hideOrder = kComicHideOrder;
      hideOrderCount = (int)std::size(kComicHideOrder);
  }

  // Helper: check if a button ID is in the responsive hidden set
  auto isResponsiveHidden = [this](ToolbarButtonID id) -> bool {
      auto idx = static_cast<unsigned>(id);
      return idx < 64 && (m_responsiveHiddenSet & (1ULL << idx)) != 0;
  };

  auto isVisibleButton = [&](const ToolbarButton &btn) {
    if (m_cropMode) {
      return isCropButton(btn.id);
    }
    // Responsive hide check (applied on top of mode-based visibility)
    if (isResponsiveHidden(btn.id)) return false;

    if (btn.id == ToolbarButtonID::Gallery && (winH < 450.0f || winW < 600.0f)) {
      return false;
    }
    auto isSlideshowButton = [](ToolbarButtonID id) {
      return id == ToolbarButtonID::SlideshowImmersiveToggle ||
             id == ToolbarButtonID::SlideshowExit ||
             id == ToolbarButtonID::AnimPrevFrame ||
             id == ToolbarButtonID::AnimPlayPause ||
             id == ToolbarButtonID::AnimNextFrame;
    };

    auto isSlideshowOnlyButton = [](ToolbarButtonID id) {
      return id == ToolbarButtonID::SlideshowImmersiveToggle ||
             id == ToolbarButtonID::SlideshowExit;
    };
    if (isSlideshowOnlyButton(btn.id) && !m_slideshowMode) {
      return false;
    }

    if (m_slideshowMode) {
      // White-list slideshow controls (play group, immersive toggle, exit, gallery, exif, pin)
      if (isSlideshowButton(btn.id) || btn.id == ToolbarButtonID::Gallery || btn.id == ToolbarButtonID::Exif || btn.id == ToolbarButtonID::Pin) {
        return btn.isEnabled;
      }
      return false;
    }

    if (m_overlayMode) {
      if (isOverlayButton(btn.id)) return true;
      if (btn.id == ToolbarButtonID::CompareZoomIn || btn.id == ToolbarButtonID::CompareZoomOut || btn.id == ToolbarButtonID::LockSize) return true;
      if (isAlwaysVisible(btn.id)) return true;
      return false;
    }
    if (m_compareMode) {
      if (btn.id == ToolbarButtonID::AnimPlayPause) return m_compareHasAnim;
      if (!isCompareButton(btn.id) && !isAlwaysVisible(btn.id)) return false;
      if (btn.id == ToolbarButtonID::CompareRawToggle && !btn.isWarning) return false;
      if (btn.id == ToolbarButtonID::CompareSave) {
        auto& primaryPane = GetPaneContext(PaneSlot::Primary);
        auto& leftPane = GetPaneContext(PaneSlot::Left);
        bool hasCrop = primaryPane.editState.HasCrop || leftPane.editState.HasCrop || g_cropState.IsActive;
        bool hasSr = (primaryPane.metadata.HasSr && primaryPane.metadata.SrScale > 1.0f) ||
                     (primaryPane.resource.promotedSrBitmap != nullptr) ||
                     (primaryPane.resource.currentSrLevel > 1.001f) ||
                     (leftPane.metadata.HasSr && leftPane.metadata.SrScale > 1.0f);
        bool isDirty = primaryPane.editState.IsDirty || leftPane.editState.IsDirty;
        return hasCrop || hasSr || isDirty;
      }
      return true;
    }
    if (m_animMode || m_slideshowMode) {
      if (btn.id == ToolbarButtonID::AnimDirtyRect) return m_animMode && g_config.ShowDirtyRectButton;
      if (btn.id == ToolbarButtonID::Prev || btn.id == ToolbarButtonID::Next || btn.id == ToolbarButtonID::Exif || btn.id == ToolbarButtonID::LockSize) return true;
      if (isAnimButton(btn.id)) return true;
      if (isAlwaysVisible(btn.id)) return true;
      return false;
    }
    if (m_comicMode) {
      // In comic mode, we hide rotate and flip, raw, extension fix, and gamut warning
      if (btn.id == ToolbarButtonID::RotateL || btn.id == ToolbarButtonID::RotateR || btn.id == ToolbarButtonID::FlipH) return false;
      if (btn.id == ToolbarButtonID::RawToggle || btn.id == ToolbarButtonID::FixExtension || btn.id == ToolbarButtonID::GamutWarning) return false;
      if (isCompareButton(btn.id)) return false;
      if (isAnimButton(btn.id) || isOverlayButton(btn.id)) return false;
      return true;
    }

    if (isCompareButton(btn.id) || isAnimButton(btn.id) || isOverlayButton(btn.id))
      return false;
    if (btn.id == ToolbarButtonID::CropApply || btn.id == ToolbarButtonID::CropCopy || btn.id == ToolbarButtonID::CropCancel)
      return false;
    if (btn.id == ToolbarButtonID::CropSave) {
      // In normal mode, only show Save button when image has unsaved edits/crop
      return GetPaneContext(PaneSlot::Primary).editState.IsDirty;
    }
    if (btn.id == ToolbarButtonID::RawToggle && !btn.isEnabled)
      return false;
    if (btn.id == ToolbarButtonID::CompareRawToggle && !btn.isWarning)
      return false;
    if (btn.id == ToolbarButtonID::FixExtension && !btn.isWarning)
      return false;
    if (btn.id == ToolbarButtonID::GamutWarning && !btn.isEnabled)
      return false;
    return true;
  };

  // Text width is based on the total frame count, never the current frame.
  m_compactFrameCounter = false;
  float counterWidth = m_animMode && !m_slideshowMode && !m_overlayMode && !m_cropMode && !m_compareMode
      ? PhotoSeek::FrameCounterWidth(m_totalFrames) * m_uiScale : 0.f;
  bool withSpeed = true;
  bool withCounter = counterWidth > 0;
  // Helper: calculate total toolbar width for the current visible button set
  int visibleCount = 0;
  auto calcTotalWidth = [&]() -> float {
    int count = 0;
    bool hasZoom = false;
    bool hasFrameTools = false;
    for (const auto &btn : m_buttons) {
      if (isVisibleButton(btn)) {
        count++;
        if (btn.id == ToolbarButtonID::AnimNextFrame) hasFrameTools = true;
      }
      if ((m_compareMode || m_overlayMode) && (btn.id == ToolbarButtonID::CompareZoomIn || btn.id == ToolbarButtonID::CompareZoomOut)) {
        if (isVisibleButton(btn)) hasZoom = true;
      }
    }
    visibleCount = count;
    float w = padX * 2 + (count * buttonWidth);
    if (count > 1) w += (count - 1) * gap;
    if ((m_compareMode || m_overlayMode) && hasZoom) {
      const float zoomGap = 2.0f * m_uiScale;
      w += (56.0f * m_uiScale) + (zoomGap * 2.0f) - gap;
    }
    if (hasFrameTools && (withSpeed || withCounter)) {
      const float speedGap = 2.0f * m_uiScale;
      w += speedGap - gap;
      if (withCounter) w += counterWidth + speedGap;
      if (withSpeed) w += 56.f * m_uiScale + speedGap;
    }
    return w;
  };

  // --- Responsive Hide Loop ---
  m_responsiveHiddenSet = 0;
  m_windowTooNarrow = false;
  float totalW = calcTotalWidth();
  // On narrow windows use the original button footprint before hiding any tools.
  if (totalW > winW && visibleCount > 0) {
    buttonSize = (std::max)(COMPACT_BUTTON_SIZE * m_uiScale,
                            std::floor(buttonSize - (totalW - winW) / visibleCount));
    buttonWidth = buttonSize;
    totalW = calcTotalWidth();
  }
  if (totalW > winW && withCounter) {
    withSpeed = false;
    totalW = calcTotalWidth();
  }

  if (totalW > winW) {
    // Progressively hide groups until it fits or we exhaust all groups
    for (int g = 0; g < hideOrderCount; ++g) {
      // Auto-fit can shrink a small GIF to the minimum viewer width. Keep
      // all three playback buttons, the counter and the independent file rail.
      if (withCounter && hideOrder[g].ids[0] == ToolbarButtonID::AnimPrevFrame) {
        gap = 2.f * m_uiScale;
        buttonWidth = 24.f * m_uiScale;
        counterWidth = PhotoSeek::FrameCounterWidth(m_totalFrames, true) * m_uiScale;
        totalW = calcTotalWidth();
        if (totalW <= winW) {
          m_compactFrameCounter = true;
          break;
        }
        // Very long counters can still overflow. Preserve direct stepping.
        buttonWidth = buttonSize;
        gap = (photoMode ? 2.f : GAP) * m_uiScale;
        withCounter = false;
        totalW = calcTotalWidth();
        if (totalW <= winW) break;
      }
      // Mark all buttons in this group as responsively hidden
      for (int k = 0; k < 4 && hideOrder[g].ids[k] != ToolbarButtonID::None; ++k) {
        auto idx = static_cast<unsigned>(hideOrder[g].ids[k]);
        if (idx < 64) m_responsiveHiddenSet |= (1ULL << idx);
      }
      totalW = calcTotalWidth();
      if (totalW <= winW) break;  // Fits now

      // If we just hid the last (core) group and it still doesn't fit → hide entire toolbar
      if (g == hideOrderCount - 1) {
        m_windowTooNarrow = true;
      }
    }
  }

  m_minRequiredWidth = totalW + (PADDING_X * 2 * m_uiScale);

  float startX = (winW - totalW) / 2.0f;
  m_layoutWidth = winW;
  m_layoutHeight = winH;
  m_multiplePhotos = g_navigator.Count() > 1;
  const float height = buttonSize + padY * 2;
  const float radius = height * .5f;
  const bool showSeek = photoMode && PhotoSeek::HasRailSpace(totalW - 2*radius, effectiveBottom, m_uiScale);
  const float minTop = showSeek ? PhotoSeek::MinRailTop(effectiveBottom, m_uiScale) : 4.f * m_uiScale;
  const float startY = std::round((std::max)(minTop, effectiveBottom - bottomMargin - height));
  if (m_bgRect.rect.left != startX || m_bgRect.rect.right != startX + totalW ||
      m_bgRect.rect.top != startY || m_bgRect.radiusX != radius) m_railGeometry.Reset();
  if (!showSeek) ClearPhotoHover();
  m_photoTrack = {};
  if (showSeek) {
      m_photoTrack = D2D1::RectF(startX + radius, PhotoSeek::HoverTop(startY, winH, m_uiScale, false),
                                 startX + totalW - radius, startY + padY);
  }

  m_bgRect = D2D1::RoundedRect(D2D1::RectF(startX, startY, startX + totalW, startY + height), radius, radius);

  // Layout Buttons
  float cx = startX + padX;
  float cy = startY + padY;
  const float stepW = 56.0f * m_uiScale;
  const float stepH = buttonSize * 0.78f;
  const float stepY = cy + (buttonSize - stepH) * 0.5f;
  const float zoomGap = 2.0f * m_uiScale;
  m_compareStepRect = D2D1::RectF(0, 0, 0, 0);
  m_compareStepUpRect = D2D1::RectF(0, 0, 0, 0);
  m_compareStepDownRect = D2D1::RectF(0, 0, 0, 0);
  m_animSpeedRect = D2D1::RectF(0, 0, 0, 0);
  m_animSpeedUpRect = D2D1::RectF(0, 0, 0, 0);
  m_animSpeedDownRect = D2D1::RectF(0, 0, 0, 0);
  m_animProgressRect = D2D1::RectF(0, 0, 0, 0);
  bool stepInserted = false;
  bool speedInserted = false;
  
  for (auto &btn : m_buttons) {
    bool visible = isVisibleButton(btn);
    // Sync Pin State
    if (btn.id == ToolbarButtonID::Pin) {
      btn.isToggled = m_isPinned;
      btn.iconGlyph = m_isPinned ? ToolbarIcons::Unpin : ToolbarIcons::Pin;
    }
    if (btn.id == ToolbarButtonID::LockSize) {
        btn.isToggled = g_runtime.LockWindowSize;
        btn.iconGlyph = g_runtime.LockWindowSize ? ToolbarIcons::Lock : ToolbarIcons::Unlock;
    }

    if (btn.id == ToolbarButtonID::CompareToggle) {
      btn.iconGlyph = ToolbarIcons::CompareToggle;
    }

    if (visible) {
      btn.rect = D2D1::RectF(cx, cy, cx + buttonWidth, cy + buttonSize);
      cx += buttonWidth + gap;

      if ((m_compareMode || m_overlayMode) && btn.id == ToolbarButtonID::CompareZoomIn && !stepInserted) {
        cx -= gap; // Backtrack to remove standard gap
        cx += zoomGap; // Padding before capsule
        m_compareStepRect = D2D1::RectF(cx, stepY, cx + stepW, stepY + stepH);
        const float stepBtnW = 14.0f * m_uiScale;
        m_compareStepUpRect = D2D1::RectF(m_compareStepRect.right - stepBtnW,
                                          m_compareStepRect.top,
                                          m_compareStepRect.right,
                                          m_compareStepRect.top +
                                              (stepH * 0.5f));
        m_compareStepDownRect = D2D1::RectF(
            m_compareStepRect.right - stepBtnW,
            m_compareStepRect.top + (stepH * 0.5f),
            m_compareStepRect.right, m_compareStepRect.bottom);
        cx += stepW + zoomGap; // Capsule width + padding after
        stepInserted = true;
      }
      
      if ((m_animMode || m_slideshowMode) && btn.id == ToolbarButtonID::AnimNextFrame &&
          !speedInserted && (withSpeed || withCounter)) {
        cx -= gap; // Backtrack standard gap
        const float speedGap = 2.0f * m_uiScale;
        cx += speedGap;
        if (withCounter) {
          m_animProgressRect = D2D1::RectF(cx, stepY, cx + counterWidth, stepY + stepH);
          cx += counterWidth + speedGap;
        }
        if (!withSpeed) continue;
        m_animSpeedRect = D2D1::RectF(cx, stepY, cx + stepW, stepY + stepH);
        const float sBtnW = 14.0f * m_uiScale;
        m_animSpeedUpRect = D2D1::RectF(m_animSpeedRect.right - sBtnW,
                                        m_animSpeedRect.top,
                                        m_animSpeedRect.right,
                                        m_animSpeedRect.top + (stepH * 0.5f));
        m_animSpeedDownRect = D2D1::RectF(
            m_animSpeedRect.right - sBtnW,
            m_animSpeedRect.top + (stepH * 0.5f),
            m_animSpeedRect.right, m_animSpeedRect.bottom);
        cx += stepW + speedGap;
        speedInserted = true;
      }
    } else {
      btn.rect = D2D1::RectF(0, 0, 0, 0); // Hide
      btn.hover.Snap(false);
    }
  }
}

const wchar_t *GetTooltipText(const ToolbarButton &btn) {
  switch (btn.id) {
  case ToolbarButtonID::SlideshowImmersiveToggle:
    return AppStrings::g.Toolbar_Tooltip_SlideshowImmersiveToggle;
  case ToolbarButtonID::SlideshowExit:
    return AppStrings::g.Toolbar_Tooltip_SlideshowExit;
  case ToolbarButtonID::Prev:
    return AppStrings::g.Toolbar_Tooltip_Prev;
  case ToolbarButtonID::Next:
    return AppStrings::g.Toolbar_Tooltip_Next;
  case ToolbarButtonID::RotateL:
    return AppStrings::g.Toolbar_Tooltip_RotateL;
  case ToolbarButtonID::RotateR:
    return AppStrings::g.Toolbar_Tooltip_RotateR;
  case ToolbarButtonID::FlipH:
    return AppStrings::g.Toolbar_Tooltip_FlipH;
  case ToolbarButtonID::LockSize:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_Unlock
                         : AppStrings::g.Toolbar_Tooltip_Lock;
  case ToolbarButtonID::Gallery:
    return AppStrings::g.Toolbar_Tooltip_Gallery;
  case ToolbarButtonID::Exif:
    return AppStrings::g.Toolbar_Tooltip_Info;
  case ToolbarButtonID::RawToggle:
    // [RAW+JPEG Pairing] On a paired item the button switches the displayed
    // file rather than the decode quality
    if (btn.isPaired)
      return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_RawPairBack
                           : AppStrings::g.Toolbar_Tooltip_RawPairView;
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_RawFull
                         : AppStrings::g.Toolbar_Tooltip_RawPreview;
  case ToolbarButtonID::CompareRawToggle:
    if (!btn.isEnabled) return nullptr;
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_RawFull
                         : AppStrings::g.Toolbar_Tooltip_RawPreview;
  case ToolbarButtonID::FixExtension:
    return AppStrings::g.Toolbar_Tooltip_FixExtension;
  case ToolbarButtonID::GamutWarning:
    return AppStrings::g.Toolbar_Tooltip_GamutWarning;
  case ToolbarButtonID::Pin:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_Unpin
                         : AppStrings::g.Toolbar_Tooltip_Pin;
  case ToolbarButtonID::CompareToggle:
    if (g_navigator.GetArchive() != nullptr) {
      return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_SinglePage : AppStrings::g.Toolbar_Tooltip_DualPage;
    }
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_NormalMode : AppStrings::g.Toolbar_Tooltip_CompareMode;
  case ToolbarButtonID::CompareOpen:
    return AppStrings::g.Toolbar_Tooltip_CompareOpen;
  case ToolbarButtonID::CompareSwap:
    return AppStrings::g.Toolbar_Tooltip_CompareSwap;
  case ToolbarButtonID::CompareLayout:
    return AppStrings::g.Toolbar_Tooltip_CompareLayout;
  case ToolbarButtonID::CompareInfo:
    return AppStrings::g.Toolbar_Tooltip_CompareInfo;
  case ToolbarButtonID::CompareDelete:
    return AppStrings::g.Toolbar_Tooltip_CompareDelete;
  case ToolbarButtonID::CompareZoomIn:
    return AppStrings::g.Toolbar_Tooltip_CompareZoomIn;
  case ToolbarButtonID::CompareZoomOut:
    return AppStrings::g.Toolbar_Tooltip_CompareZoomOut;
  case ToolbarButtonID::CompareSyncZoom:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_CompareSyncZoomOn : AppStrings::g.Toolbar_Tooltip_CompareSyncZoomOff;
  case ToolbarButtonID::CompareSyncPan:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_CompareSyncPanOn : AppStrings::g.Toolbar_Tooltip_CompareSyncPanOff;
  case ToolbarButtonID::CompareSave:
    return AppStrings::g.Toolbar_Tooltip_CompareSave;
  case ToolbarButtonID::CompareExit:
    return AppStrings::g.Toolbar_Tooltip_CompareExit;
  case ToolbarButtonID::AnimPlayPause:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_AnimPause : AppStrings::g.Toolbar_Tooltip_AnimPlay;
  case ToolbarButtonID::AnimPrevFrame:
    return AppStrings::g.Toolbar_Tooltip_AnimPrev;
  case ToolbarButtonID::AnimNextFrame:
    return AppStrings::g.Toolbar_Tooltip_AnimNext;
  case ToolbarButtonID::AnimDirtyRect:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_AnimDirtyOn : AppStrings::g.Toolbar_Tooltip_AnimDirtyOff;
  case ToolbarButtonID::OverlayAlphaUp:
    return AppStrings::g.Toolbar_Tooltip_OverlayAlphaUp;
  case ToolbarButtonID::OverlayAlphaDown:
    return AppStrings::g.Toolbar_Tooltip_OverlayAlphaDown;
  case ToolbarButtonID::OverlayPassthrough:
    return btn.isToggled ? AppStrings::g.Toolbar_Tooltip_OverlayPassthroughOff : AppStrings::g.Toolbar_Tooltip_OverlayPassthroughOn;
  case ToolbarButtonID::OverlayExit:
    return AppStrings::g.Toolbar_Tooltip_OverlayExit;
  case ToolbarButtonID::CropCopy:
    return AppStrings::g.Toolbar_Tooltip_CropCopy;
  case ToolbarButtonID::CropSave:
    return AppStrings::g.Toolbar_Tooltip_CropSave;
  case ToolbarButtonID::CropApply:
    return AppStrings::g.Toolbar_Tooltip_CropApply;
  case ToolbarButtonID::CropCancel:
    return AppStrings::g.Toolbar_Tooltip_CropCancel;
  default:
    return nullptr;
  }
}

bool Toolbar::HitsPhotoTrack(float x, float y) const {
  y -= LiftOffset();
  const auto& r = m_photoTrack;
  const float padding = m_bgRect.radiusX - 3.f * m_uiScale;
  return r.right > r.left && y >= r.top && y < r.bottom &&
         x >= r.left - padding && x <= r.right + padding;
}

bool Toolbar::OnPhotoPreviewWheel(float x, float y, int delta, float& percent) {
  // Wheel events can arrive without a preceding move. Hit-test their actual
  // coordinates, keeping the GIF timeline and the button row independent.
  if (!IsInteractable() || IsSeekingPhoto() || m_isDraggingProgress || !HitTest(x, y) ||
      !HitsPhotoTrack(x, y) || g_navigator.Count() < 2) return false;
  OnMouseMove(x, y);
  percent = m_previewWheel.Apply(percent, delta, WHEEL_DELTA);
  return true; // Consume partial notches and input at either limit too.
}

bool Toolbar::BeginPhotoSeek(float x, float y) {
  if (!HitsPhotoTrack(x, y) || g_navigator.Count() < 2) return false;
  EndPhotoPreviewResize();
  m_railHover.Snap(true);
  m_seekCount = static_cast<int>(g_navigator.Count());
  m_railPointer.Press(x);
  UpdatePhotoSeek(x);
  return true;
}

bool Toolbar::UpdatePhotoSeek(float x) {
  // Multiple files can share one pixel. Preserve the current index on a
  // stationary click, without introducing a dead zone around the light.
  const auto& r = m_photoTrack;
  const bool moved = m_railPointer.Move(x, true);
  const int index = x == m_railPointer.start
      ? PhotoSeek::HoverIndex(x, r.left, r.right, m_seekCount, g_navigator.Index(), PhotoSeek::PixelTolerance)
      : PhotoSeek::IndexAt(x, r.left, r.right, m_seekCount);
  if (index == m_seekIndex) return moved;
  m_seekIndex = index;
  return true;
}

int Toolbar::EndPhotoSeek() {
  const int target = m_seekCount == static_cast<int>(g_navigator.Count()) ? m_seekIndex : -1;
  m_seekPaint = {};
  m_railPointer.Release();
  m_photoHover = -1;
  m_fadingPhoto = target;
  m_previewWheel.Reset();
  m_railHover.Set(false, QuickView::Motion::Now(), MotionEnabled() ? ToolbarSpring::PreviewOut : 0.0);
  m_seekCount = 0;
  m_seekIndex = -1;
  return target;
}

bool Toolbar::HitsFrameCounter(float x, float y) const {
  y -= LiftOffset();
  const auto& r = m_animProgressRect;
  return ShowsFrameCounter() &&
         x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

bool Toolbar::BeginFrameSeek(float x, float y) {
  if (!HitsFrameCounter(x, y)) return false;
  OnMouseMove(x, y);
  m_isDraggingProgress = m_animProgressHover = true;
  m_frameWheelRemainder = 0;
  UpdateFrameSeek(x);
  return true;
}

bool Toolbar::UpdateFrameSeek(float x) {
  if (!m_isDraggingProgress || m_animProgressRect.right <= m_animProgressRect.left) return false;
  m_animSeekHoverProgress = PhotoSeek::FrameProgress(x, m_animProgressRect.left, m_animProgressRect.right, m_uiScale);
  return true;
}

bool Toolbar::OnFrameWheel(float x, float y, int delta, int& steps) {
  if (!IsInteractable() || IsSeekingPhoto() || m_isDraggingProgress || !HitTest(x, y) || !HitsFrameCounter(x, y)) return false;
  m_frameWheelRemainder -= delta;
  steps = m_frameWheelRemainder / WHEEL_DELTA;
  m_frameWheelRemainder %= WHEEL_DELTA;
  return true;
}

void Toolbar::DrawPhotoRail(ID2D1RenderTarget* rt, float x, const PhotoSeek::Rail& rail,
                            PhotoSeek::LightPosition light, float hover) {
  const auto& rect = m_bgRect.rect;
  const float r = m_bgRect.radiusX;
  // Cache the entire silhouette, including both tapered shoulders. Moving a
  // reflection only shifts a gradient, even along the curved sections.
  if (!m_railGeometry) {
    ComPtr<ID2D1Factory> factory;
    rt->GetFactory(&factory);
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (!factory || FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    auto at = [&](float t, bool right, float dt = 0.f) {
      const auto p = PhotoSeek::Shoulder(t, r, rail.thickness);
      const float dx = p.x + dt * p.dx;
      return D2D1::Point2F(right ? rect.right - dx : rect.left + dx, rect.top + p.y + dt * p.dy);
    };
    auto arc = [&](D2D1_POINT_2F end) {
      sink->AddArc(D2D1::ArcSegment(end, D2D1::SizeF(r, r), 0.f,
          D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
    };
    auto shoulder = [&](bool right) {
      constexpr int segments = 6;
      for (int i = 0; i < segments; ++i) {
        const float a = float(right ? i : segments - i) / segments;
        const float b = float(right ? i + 1 : segments - i - 1) / segments;
        const float d = (b - a) / 3;
        sink->AddBezier(D2D1::BezierSegment(at(a, right, d), at(b, right, -d), at(b, right)));
      }
    };
    sink->BeginFigure(at(0, false), D2D1_FIGURE_BEGIN_FILLED);
    arc(D2D1::Point2F(rect.left + r, rect.top));
    sink->AddLine(D2D1::Point2F(rect.right - r, rect.top));
    arc(at(0, true));
    shoulder(true);
    sink->AddLine(at(1, false));
    shoulder(false);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close())) return;
    m_railGeometry = std::move(path);
  }

  const auto& palette = QuickView::UI::Theme::GetThemePalette();
  const auto paint = PhotoSeek::MaterialFor(palette, m_highContrast);
  using QuickView::UI::Theme::AccentRgb;
  const uint64_t key = (uint64_t(palette.isLight) << 48) |
      (uint64_t(AccentRgb(palette.accentFill)) << 24) | AccentRgb(palette.accentText);
  if (!m_highContrast && key != m_railColorKey) {
    m_railInk.Reset();
    m_railLight.Reset();
    auto collection = [rt](const auto& stops) {
      ComPtr<ID2D1GradientStopCollection> colors;
      rt->CreateGradientStopCollection(stops, static_cast<UINT32>(std::size(stops)), &colors);
      return colors;
    };
    const D2D1_GRADIENT_STOP ramp[] = {{0.f, paint.start}, {1.f, paint.end}};
    const D2D1_GRADIENT_STOP lightStops[] = {
        {0.f, {1,1,1,0}}, {.18f, {1,1,1,.07f}}, {.32f, {1,1,1,.36f}},
        {.5f, {1,1,1,.98f}}, {.68f, {1,1,1,.36f}}, {.82f, {1,1,1,.07f}}, {1.f, {1,1,1,0}}
    };
    const auto linear = D2D1::LinearGradientBrushProperties({0,0}, {1,0});
    if (auto c = collection(ramp)) rt->CreateLinearGradientBrush(linear, c.Get(), &m_railInk);
    if (auto c = collection(lightStops)) rt->CreateLinearGradientBrush(linear, c.Get(), &m_railLight);
    m_railColorKey = key;
  }
  m_brushWork->SetColor(paint.track);
  rt->FillGeometry(m_railGeometry.Get(), m_brushWork.Get());
  {
    auto clip = rect;
    const bool complete = x >= m_photoTrack.right && rail.radius == 0.f;
    if (!complete) clip.right = x;
    rt->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
    m_brushWork->SetColor(paint.end);
    ID2D1Brush* ink = m_brushWork.Get();
    if (!m_highContrast && m_railInk) {
      m_railInk->SetStartPoint({rect.left + .12f * r, rect.top});
      m_railInk->SetEndPoint({x, rect.top});
      ink = m_railInk.Get();
    }
    rt->FillGeometry(m_railGeometry.Get(), ink);
    rt->PopAxisAlignedClip();
    // The rounded end sits on the same index as the drag disk. At the
    // last photo the full tapered shoulder finishes the stroke instead.
    if (!complete && rail.radius == 0.f) {
      const float cap = rail.thickness * .5f;
      rt->FillEllipse(D2D1::Ellipse({x, rail.centerY}, cap, cap), ink);
    }
  }
  if (hover > 0 && !m_highContrast && m_railLight) {
    const float half = 14.f * m_uiScale;
    m_railLight->SetStartPoint({light.x - half, rect.top});
    m_railLight->SetEndPoint({light.x + half, rect.top});
    m_railLight->SetOpacity(hover);
    rt->FillGeometry(m_railGeometry.Get(), m_railLight.Get());
  }
  if (rail.radius > 0.f) {
    const auto center = D2D1::Point2F(light.x, light.y);
    const float inner = rail.radius - rail.rim;
    m_brushWork->SetColor(paint.rim);
    rt->FillEllipse(D2D1::Ellipse(center, rail.radius, rail.radius), m_brushWork.Get());
    m_brushWork->SetColor({1,1,1,1});
    rt->FillEllipse(D2D1::Ellipse(center, inner, inner), m_brushWork.Get());
  }
}

// Both surfaces sample the same unmodified backdrop. Each has its own glass
// engine so the two differently sized shadow masks can stay cached.
void Toolbar::DrawPanel(ID2D1RenderTarget* rt, QuickView::UI::GeekGlass::GeekGlassEngine& glass,
                        D2D1_ROUNDED_RECT panel) {
  ComPtr<ID2D1DeviceContext> dc;
  const float opacity = g_config.GlassPanelsOpacity / 100.f;
  m_brushBg->SetOpacity(opacity);
  if (!m_bgCmdList || FAILED(rt->QueryInterface(IID_PPV_ARGS(&dc)))) {
    rt->FillRoundedRectangle(panel, m_brushBg.Get());
    return;
  }
  auto config = QuickView::UI::GeekGlass::GetGlobalThemeConfig();
  config.panelBounds = panel.rect;
  config.cornerRadius = panel.radiusX;
  config.blurStandardDeviation *= m_uiScale;
  config.customTintColor.a = config.tintAlpha;
  config.opacity = opacity;
  config.pBackgroundCommandList = m_bgCmdList;
  config.backgroundTransform = m_bgTransform;
  config.backgroundTransform._32 -= LiftOffset();
  glass.InitializeResources(dc.Get());
  glass.DrawGeekGlassPanel(dc.Get(), config);
  if (config.enableGeekGlass) {
    rt->FillRoundedRectangle(panel, m_brushBg.Get());
    glass.DrawGeekGlassToppings(dc.Get(), config);
  }
}

void Toolbar::DrawPhotoPreview(ID2D1RenderTarget* rt, const PhotoSeek::PreviewLayout& f,
                               ID2D1Bitmap* bitmap, int preview, int count, float opacity) {
  if (opacity <= 0 || f.imageHeight <= 0 || f.imageWidth <= 0) return;
  const float s = m_uiScale, cx = f.centerX;
  const float content = m_photoContent.Observe(preview, bitmap && f.bitmapScale > 0,
                                               MotionEnabled(), QuickView::Motion::Now());
  if (bitmap && content > 0) {
    // Reveal the photo and its glass rim together once the size is known.
    // Cached thumbnails still follow the pointer immediately.
    const float alpha = opacity * content;
    if (alpha < 1.f && !m_previewLayer) rt->CreateLayer(&m_previewLayer);
    const bool fading = alpha < 1.f && m_previewLayer;
    if (fading) {
      auto params = D2D1::LayerParameters();
      const float spread = 42 * s;
      const float extent = f.halfWidth + spread;
      params.contentBounds = D2D1::RectF(cx - extent, f.top - spread, cx + extent, f.bottom + spread);
      params.opacity = alpha;
      rt->PushLayer(params, m_previewLayer.Get());
    }

    const float inset = PhotoSeek::GlassInset * s;
    const float outer = f.imageRadius + inset;
    const auto panel = D2D1::RoundedRect(
        D2D1::RectF(cx - f.halfWidth, f.top, cx + f.halfWidth, f.bottom), outer, outer);
    DrawPanel(rt, m_previewGlass, panel);
    const auto box = D2D1::RectF(panel.rect.left + inset, f.top + inset,
                                panel.rect.right - inset, f.bottom - inset);
    if (!m_previewBrush) rt->CreateBitmapBrush(bitmap, &m_previewBrush);
    if (m_previewBrush) {
      m_previewBrush->SetBitmap(bitmap);
      m_previewBrush->SetTransform(D2D1::Matrix3x2F::Scale(f.bitmapScale, f.bitmapScale) *
                                   D2D1::Matrix3x2F::Translation(box.left, box.top));
      const auto image = D2D1::RoundedRect(box, f.imageRadius, f.imageRadius);
      rt->FillRoundedRectangle(image, m_previewBrush.Get());
      m_previewBrush->SetBitmap(nullptr);
      m_brushWork->SetColor({1,1,1,.22f});
      rt->DrawRoundedRectangle(image, m_brushWork.Get(), .55f * s);
    } else {
      rt->DrawBitmap(bitmap, box);
    }
    if (fading) rt->PopLayer();
  }

  // An independent, contrast-stable tag. Reserve the width for the largest
  // index, so passing 9, 99, ... never shifts or resizes the label.
  wchar_t label[32];
  const bool adjusting = m_previewWheel.Adjusting();
  if (adjusting) swprintf_s(label, L"%.0f%%", g_config.PhotoPreviewPercent);
  else swprintf_s(label, L"%d / %d", preview + 1, count);
  int digits = 1;
  for (int n = count; n >= 10; n /= 10) ++digits;
  const float half = (std::min)((adjusting ? 24.f : 15.5f + digits * 7.5f) * s, f.usableWidth / 2 - 3 * s);
  if (!adjusting && half < (11.f + digits * 7.f) * s)
    swprintf_s(label, L"%d", preview + 1);
  const float bx = std::clamp(cx, half + 3*s, (std::max)(half + 3*s, f.usableWidth - half - 3*s));
  const float r = PhotoSeek::BadgeHeight * s / 2;
  const auto box = D2D1::RectF(bx - half, f.badgeTop, bx + half, f.badgeTop + 2*r);
  const auto badge = D2D1::RoundedRect(box, r, r);
  m_brushWork->SetOpacity(opacity);
  m_brushWork->SetColor({.045f,.055f,.082f, m_highContrast ? 1.f : .79f});
  rt->FillRoundedRectangle(badge, m_brushWork.Get());
  m_brushWork->SetColor({1,1,1,.26f});
  rt->DrawRoundedRectangle(badge, m_brushWork.Get(), .55f*s);
  m_brushWork->SetColor({1,1,1,1});
  rt->DrawText(label, static_cast<UINT32>(wcslen(label)), m_textFormatUI.Get(), box,
               m_brushWork.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
  m_brushWork->SetOpacity(1.f);
}

void Toolbar::Render(ID2D1RenderTarget *pRT, float controlWidth) {
  // Directory enumeration may finish after the initial window layout.
  if (m_multiplePhotos != (g_navigator.Count() > 1)) UpdateLayout(m_layoutWidth, m_layoutHeight);
  if (!IsVisible())
    return;

  if (m_windowTooNarrow)
    return;

  extern GalleryOverlay g_gallery;
  extern SettingsOverlay g_settingsOverlay;
  extern HelpOverlay g_helpOverlay;
  bool isFullGridGallery = g_gallery.IsVisible() && g_gallery.GetMode() == GalleryMode::FullGrid;
  if (g_settingsOverlay.IsVisible() || g_helpOverlay.IsVisible() || isFullGridGallery) return;

  CreateResources(pRT);

  const auto& tp = QuickView::UI::Theme::GetThemePalette();
  bool isLight = tp.isLight;
  m_brushBg->SetColor(isLight ? D2D1::ColorF(0.95f, 0.95f, 0.97f, 1.0f) : D2D1::ColorF(0.08f, 0.08f, 0.10f, 1.0f));
  m_brushIcon->SetColor(isLight ? D2D1::ColorF(D2D1::ColorF::Black) : D2D1::ColorF(D2D1::ColorF::White));
  m_brushIconActive->SetColor(tp.accentText);
  m_brushIconDisabled->SetColor(isLight ? D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.3f) : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.3f));
  m_brushWarning->SetColor(tp.error);
  m_brushHover->SetColor(tp.hoverTint);

  const bool fading = m_fade.Value() < 1.0f;
  if (fading && !m_toolbarLayer) pRT->CreateLayer(&m_toolbarLayer);
  const bool group = fading && m_toolbarLayer;
  D2D1::Matrix3x2F transform;
  if (fading) {
    pRT->GetTransform(&transform);
    pRT->SetTransform(D2D1::Matrix3x2F::Translation(0, LiftOffset()) * transform);
  }
  {
    D2D1_LAYER_PARAMETERS params = D2D1::LayerParameters();
    params.contentBounds = m_bgRect.rect;
    
    // [Fix] Expand layer bounds to accommodate shadow diffusion
    // Gaussian shadow standard deviation is 12.0f * uiScale, 3-sigma is 36.0f. 
    // We add a 60px margin to be safe.
    float shadowMargin = 60.0f * m_uiScale;
    params.contentBounds.left -= shadowMargin;
    params.contentBounds.top -= shadowMargin;
    params.contentBounds.right += shadowMargin;
    params.contentBounds.bottom += shadowMargin;

    const auto& track = m_photoTrack;
    const int count = static_cast<int>(g_navigator.Count());
    const int active = PhotoPreviewIndex();
    const int preview = active >= 0 ? active : m_fadingPhoto;
    const float hover = IsSeekingPhoto() ? 1.f : m_railHover.Value();
    const bool showPreview = hover > 0 && track.right > track.left && m_textFormatUI && preview >= 0 && preview < count;
    const bool dragging = IsSeekingPhoto() && m_seekCount == count && m_railPointer.dragged;
    const auto rail = PhotoSeek::RailAt(m_bgRect.rect.top, m_uiScale, dragging);
    const auto light = PhotoSeek::LightAt(m_railPointer.x, track.left, track.right, m_bgRect.radiusX, rail);
    PhotoSeek::PreviewLayout frame{};
    ComPtr<ID2D1Bitmap> previewBitmap;
    if (showPreview) {
      // This lookup is cache-only. Measure and draw the same decoded frame,
      // even when the worker replaces a low-resolution thumbnail mid-paint.
      previewBitmap = LookupPhotoPreview(preview, pRT);
      const auto size = previewBitmap ? previewBitmap->GetSize() : D2D1_SIZE_F{};
      const float bottom = m_bgRect.rect.top - 13.f * m_uiScale;
      frame = PhotoSeek::LayoutPreview(light.x, m_layoutWidth, bottom, m_uiScale,
                                       g_config.PhotoPreviewPercent, controlWidth, size.width, size.height);
      // Translate the card as one unit; never recompute available height
      // from the animated position in a short window.
      const float lift = 3.f * (1 - hover) * m_uiScale;
      frame.top += lift;
      frame.bottom += lift;
      frame.imageCenterY += lift;
      frame.badgeTop += lift;
      const float extent = (std::max)(frame.halfWidth + shadowMargin, 100 * m_uiScale);
      params.contentBounds.left = (std::min)(params.contentBounds.left, frame.centerX - extent);
      params.contentBounds.right = (std::max)(params.contentBounds.right, frame.centerX + extent);
      params.contentBounds.top = (std::min)(params.contentBounds.top, frame.badgeTop - shadowMargin);
    }
    if (group) {
      // Include button descriptions in the same moving group. A tooltip used
      // to appear at full opacity while the toolbar itself was still hidden.
      params.contentBounds.top = (std::min)(params.contentBounds.top, m_bgRect.rect.top - 110 * m_uiScale);
      params.contentBounds.left -= 100 * m_uiScale;
      params.contentBounds.right += 100 * m_uiScale;
      params.opacity = m_fade.Value();
      pRT->PushLayer(params, m_toolbarLayer.Get());
    } else pRT->PushAxisAlignedClip(params.contentBounds, D2D1_ANTIALIAS_MODE_ALIASED);

    DrawPanel(pRT, m_geekGlass, m_bgRect);
    if (track.right > track.left) {
      const float x = dragging ? light.x : PhotoSeek::Position(g_navigator.Index(), track.left, track.right, count);
      DrawPhotoRail(pRT, x, rail, light, hover);
      if (showPreview)
        DrawPhotoPreview(pRT, frame, previewBitmap.Get(), preview, count, hover);
    }
    // File selection owns the top edge. GIF frame selection lives beside playback.
    if (ShowsFrameCounter() && m_textFormatUI) {
      const auto& box = m_animProgressRect;
      const bool active = m_animProgressHover || m_isDraggingProgress;
      if (active) {
        m_brushWork->SetColor(tp.accentSubtle);
        pRT->FillRoundedRectangle(D2D1::RoundedRect(box, 6*m_uiScale, 6*m_uiScale), m_brushWork.Get());
      }
      const unsigned frame = PhotoSeek::FrameAt(m_isDraggingProgress ? m_animSeekHoverProgress : m_animProgress, m_totalFrames);
      wchar_t label[32];
      swprintf_s(label, m_compactFrameCounter ? L"%u/%u" : L"%u / %u", frame + 1, m_totalFrames);
      pRT->DrawText(label, static_cast<UINT32>(wcslen(label)), m_textFormatUI.Get(), box,
                    active ? m_brushIconActive.Get() : m_brushIcon.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    for (const auto &btn : m_buttons) {
      if (btn.rect.right == 0)
        continue;

      ID2D1SolidColorBrush *pBrush = m_brushIcon.Get();
      if (btn.isToggled)
        pBrush = m_brushIconActive.Get();
      if (btn.isWarning && btn.id != ToolbarButtonID::CompareRawToggle)
        pBrush = m_brushWarning.Get();
      if (btn.id == ToolbarButtonID::CompareRawToggle && !btn.isEnabled)
        pBrush = m_brushIconDisabled.Get();
      if (btn.id == ToolbarButtonID::LockSize && btn.isToggled)
        pBrush = m_brushIconActive.Get();
      if (btn.id == ToolbarButtonID::Pin && btn.isToggled)
        pBrush = m_brushIconActive.Get();
      // [v10.5] Animation button states
      if (btn.id == ToolbarButtonID::AnimPlayPause && m_animPlaying)
        pBrush = m_brushIconActive.Get();
      if (btn.id == ToolbarButtonID::AnimDirtyRect && m_animDirtyRect)
        pBrush = m_brushIconActive.Get();
      if (btn.id == ToolbarButtonID::CropSave || btn.id == ToolbarButtonID::CropApply)
        pBrush = m_brushIconActive.Get();
      if (btn.id == ToolbarButtonID::CropCancel)
        pBrush = m_brushWarning.Get();

      const float highlight = btn.hover.Value();
      if (highlight > 0.f && !IsSeekingPhoto() && pBrush != m_brushIconDisabled.Get()) {
        const auto disk = ToolbarStyle::HoverDisk(btn.rect);
        auto style = ToolbarStyle::ButtonHover(tp, m_highContrast);
        style.fill.a *= highlight;
        style.edge.a *= highlight;
        m_brushWork->SetColor(style.fill);
        pRT->FillEllipse(disk, m_brushWork.Get());
        m_brushWork->SetColor(style.edge);
        pRT->DrawEllipse(disk, m_brushWork.Get(), (std::max)(1.f, .75f * m_uiScale));
        // Keep warning glyphs and toggled controls distinct from navigation.
        const auto from = pBrush->GetColor();
        const auto to = pBrush == m_brushWarning.Get() ? style.warning :
                        pBrush == m_brushIconActive.Get() ? style.active : style.icon;
        m_brushWork->SetColor({std::lerp(from.r, to.r, highlight), std::lerp(from.g, to.g, highlight),
                               std::lerp(from.b, to.b, highlight), 1.f});
        pBrush = m_brushWork.Get();
      }

      const float targetSize = (btn.rect.bottom - btn.rect.top) *
          (btn.id == ToolbarButtonID::CompareExit ? 21.f / 48.f : .5f);
      float padX = ((btn.rect.right - btn.rect.left) - targetSize) * 0.5f;
      float padY = ((btn.rect.bottom - btn.rect.top) - targetSize) * 0.5f;
      D2D1_RECT_F iconRect = D2D1::RectF(
          btn.rect.left + padX, btn.rect.top + padY,
          btn.rect.right - padX, btn.rect.bottom - padY);

      // RotateL: mirror the shared Transform icon horizontally
      if (btn.id == ToolbarButtonID::RotateL) {
        D2D1::Matrix3x2F originalTransform;
        pRT->GetTransform(&originalTransform);
        float cx = (btn.rect.left + btn.rect.right) * 0.5f;
        float cy = (btn.rect.top + btn.rect.bottom) * 0.5f;
        pRT->SetTransform(
            D2D1::Matrix3x2F::Scale(-1.0f, 1.0f, D2D1::Point2F(cx, cy)) *
            originalTransform);
        GeekIconRenderer::DrawVectorIcon(pRT, *btn.iconGlyph, iconRect, pBrush);
        pRT->SetTransform(originalTransform);
        continue;
      }

      GeekIconRenderer::DrawVectorIcon(pRT, *btn.iconGlyph, iconRect, pBrush);
    }


    const auto drawChevron = [&](const D2D1_RECT_F &rect, const GeekIcons::VectorIcon &icon) {
      const float cx = (rect.left + rect.right) * 0.5f;
      const float cy = (rect.top + rect.bottom) * 0.5f;
      const float half = (std::min)(9.0f * m_uiScale, .48f * (rect.bottom - rect.top));
      GeekIconRenderer::DrawVectorIcon(pRT, icon,
          D2D1::RectF(cx - half, cy - half, cx + half, cy + half), m_brushIcon.Get());
    };

    if ((m_compareMode || m_overlayMode) && m_compareStepRect.right > m_compareStepRect.left) {
      D2D1_ROUNDED_RECT stepRect = D2D1::RoundedRect(
          m_compareStepRect, 6.0f * m_uiScale, 6.0f * m_uiScale);
      pRT->FillRoundedRectangle(stepRect, m_brushHover.Get());

      if (m_compareStepUpHover) {
        D2D1_ROUNDED_RECT upRect = D2D1::RoundedRect(
            m_compareStepUpRect, 4.0f * m_uiScale, 4.0f * m_uiScale);
        pRT->FillRoundedRectangle(upRect, m_brushIconActive.Get());
      } else if (m_compareStepDownHover) {
        D2D1_ROUNDED_RECT downRect = D2D1::RoundedRect(
            m_compareStepDownRect, 4.0f * m_uiScale, 4.0f * m_uiScale);
        pRT->FillRoundedRectangle(downRect, m_brushIconActive.Get());
      }

      const float stepBtnW = 14.0f * m_uiScale;
      D2D1_RECT_F divider = D2D1::RectF(
          m_compareStepRect.right - stepBtnW, m_compareStepRect.top + 2.0f * m_uiScale,
          m_compareStepRect.right - stepBtnW + 1.0f, m_compareStepRect.bottom - 2.0f * m_uiScale);
      pRT->FillRectangle(divider, m_brushIconDisabled.Get());

      wchar_t buf[16]{};
      swprintf_s(buf, L"%.1f%%", m_compareZoomStepPercent);
      D2D1_RECT_F textRect = D2D1::RectF(
          m_compareStepRect.left + 2.0f * m_uiScale, m_compareStepRect.top,
          m_compareStepRect.right - stepBtnW, m_compareStepRect.bottom);
      IDWriteTextFormat *stepFormat = m_textFormatUI.Get();
      
      // Use standard DrawText which handles standard fonts correctly
      pRT->DrawText(buf, (UINT32)wcslen(buf), stepFormat, textRect, m_brushIcon.Get());

      drawChevron(m_compareStepUpRect, *ToolbarIcons::ComboUp);
      drawChevron(m_compareStepDownRect, *ToolbarIcons::ComboDown);
    }
    
    // [v10.5] Animation speed capsule
    if ((m_animMode || m_slideshowMode) && m_animSpeedRect.right > m_animSpeedRect.left) {
      D2D1_ROUNDED_RECT speedRect = D2D1::RoundedRect(
          m_animSpeedRect, 6.0f * m_uiScale, 6.0f * m_uiScale);
      pRT->FillRoundedRectangle(speedRect, m_brushHover.Get());

      if (m_animSpeedUpHover) {
        D2D1_ROUNDED_RECT upRect = D2D1::RoundedRect(
            m_animSpeedUpRect, 4.0f * m_uiScale, 4.0f * m_uiScale);
        pRT->FillRoundedRectangle(upRect, m_brushIconActive.Get());
      } else if (m_animSpeedDownHover) {
        D2D1_ROUNDED_RECT downRect = D2D1::RoundedRect(
            m_animSpeedDownRect, 4.0f * m_uiScale, 4.0f * m_uiScale);
        pRT->FillRoundedRectangle(downRect, m_brushIconActive.Get());
      }

      const float sBtnW = 14.0f * m_uiScale;
      D2D1_RECT_F divider = D2D1::RectF(
          m_animSpeedRect.right - sBtnW, m_animSpeedRect.top + 2.0f * m_uiScale,
          m_animSpeedRect.right - sBtnW + 1.0f, m_animSpeedRect.bottom - 2.0f * m_uiScale);
      pRT->FillRectangle(divider, m_brushIconDisabled.Get());

      wchar_t buf[16]{};
      swprintf_s(buf, L"%.2gx", m_animSpeedMult);
      D2D1_RECT_F textRect = D2D1::RectF(
          m_animSpeedRect.left + 2.0f * m_uiScale, m_animSpeedRect.top,
          m_animSpeedRect.right - sBtnW, m_animSpeedRect.bottom);
      IDWriteTextFormat *sFmt = m_textFormatUI.Get();
      pRT->DrawText(buf, (UINT32)wcslen(buf), sFmt, textRect, m_brushIcon.Get());

      drawChevron(m_animSpeedUpRect, *ToolbarIcons::ComboUp);
      drawChevron(m_animSpeedDownRect, *ToolbarIcons::ComboDown);
    }
    if (!group) pRT->PopAxisAlignedClip();
    if (!showPreview) DrawTooltip(pRT);
    if (group) pRT->PopLayer();
  }
  if (fading) pRT->SetTransform(transform);
}

void Toolbar::DrawTooltip(ID2D1RenderTarget* pRT) {
  const auto& tp = QuickView::UI::Theme::GetThemePalette();
  const wchar_t *activeTip = nullptr;
  D2D1_RECT_F activeRect = {0, 0, 0, 0};

  for (const auto &btn : m_buttons) {
    if (btn.hover.Target()) {
      activeTip = GetTooltipText(btn);
      activeRect = btn.rect;
      break;
    }
  }

  if (!activeTip && m_animProgressHover && !m_isDraggingProgress && m_animProgressRect.right > m_animProgressRect.left) {
    activeTip = AppStrings::g.Toolbar_Tooltip_FrameCounter;
    activeRect = m_animProgressRect;
  }

  if (!activeTip && (m_animMode || m_slideshowMode) && m_animSpeedHover) {
    activeTip = AppStrings::g.Toolbar_Tooltip_AnimSpeed;
    activeRect = m_animSpeedRect;
  }

  if (activeTip && activeTip[0] != 0) {
    static ComPtr<IDWriteTextFormat> tooltipFormat;
    static float tooltipScale = 0.0f;
    if (tooltipFormat && fabsf(tooltipScale - m_uiScale) >= 0.001f) {
      tooltipFormat.Reset();
    }
    if (!tooltipFormat && m_dwriteFactory) {
      m_dwriteFactory->CreateTextFormat(
          UiFont::Family(), NULL, DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
          12.0f * m_uiScale, AppStrings::g.CurrentLocale, &tooltipFormat);
      if (tooltipFormat) {
        tooltipFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        tooltipFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        tooltipScale = m_uiScale;
      }
    }

    if (tooltipFormat) {
      size_t tipLen = wcslen(activeTip);
      ComPtr<IDWriteTextLayout> textLayout;
      float tipWidth = tipLen * 10.0f * m_uiScale + 16.0f * m_uiScale;
      float tipHeight = 22.f * m_uiScale;
      const float maxTextWidth = (std::max)(1.f, (std::min)(500.f * m_uiScale, m_layoutWidth - 26.f * m_uiScale));
      if (m_dwriteFactory) {
        m_dwriteFactory->CreateTextLayout(activeTip, (UINT32)tipLen,
                                          tooltipFormat.Get(), maxTextWidth,
                                          80.f * m_uiScale, &textLayout);
        if (textLayout) {
          DWRITE_TEXT_METRICS metrics{};
          if (SUCCEEDED(textLayout->GetMetrics(&metrics))) {
            tipWidth = metrics.width + 16.f * m_uiScale;
            if (metrics.lineCount > 1) tipHeight = metrics.height + 6.f * m_uiScale;
          }
        }
      }
      tipWidth = (std::min)(tipWidth, (std::max)(1.f, m_layoutWidth - 10.f * m_uiScale));
      tipHeight = (std::min)(tipHeight, (std::max)(22.f * m_uiScale, m_bgRect.rect.top - 12.f * m_uiScale));
      float tipX = (activeRect.left + activeRect.right) / 2 - tipWidth / 2;
      float tipY = m_bgRect.rect.top - tipHeight - 8.0f * m_uiScale;
      // In a tiny auto-sized window a normal tooltip can cover the entire
      // animation. Leave the center clear while the frame tools are in use.
      const float centerY = m_layoutHeight * .5f;
      if (m_animMode && tipY < centerY + 12.f * m_uiScale)
        tipY = (std::max)(4.f * m_uiScale, centerY - 12.f * m_uiScale - tipHeight);
      tipX = (std::min)(tipX, m_layoutWidth - tipWidth - 5.f * m_uiScale);
      if (tipX < 5.0f * m_uiScale)
        tipX = 5.0f * m_uiScale;
      D2D1_RECT_F tipRect =
          D2D1::RectF(tipX, tipY, tipX + tipWidth, tipY + tipHeight);
      m_brushWork->SetColor(tp.tooltipBg);
      pRT->FillRoundedRectangle(
          D2D1::RoundedRect(tipRect, 4.0f * m_uiScale, 4.0f * m_uiScale),
          m_brushWork.Get());
      pRT->DrawText(activeTip, (UINT32)tipLen, tooltipFormat.Get(), tipRect,
                    m_brushIcon.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
  }
}

bool Toolbar::OnMouseMove(float x, float y) {
  if (m_windowTooNarrow) return false;
  const auto& r = m_photoTrack;
  const int count = static_cast<int>(g_navigator.Count());
  const int hover = IsInteractable() && !m_isDraggingProgress && HitsPhotoTrack(x, y)
      ? PhotoSeek::HoverIndex(x, r.left, r.right, count, g_navigator.Index(), PhotoSeek::PixelTolerance) : -1;
  bool changed = m_photoHover != hover;
  if (changed) EndPhotoPreviewResize();
  if (hover >= 0 && !IsSeekingPhoto() && m_railPointer.Move(x, false)) changed = true;
  m_photoHover = hover;
  if (hover >= 0) m_fadingPhoto = hover;
  const bool show = hover >= 0 || IsSeekingPhoto();
  const double now = QuickView::Motion::Now();
  m_railHover.Set(show, now,
      !MotionEnabled() ? 0.0 : show ? ToolbarSpring::PreviewIn : ToolbarSpring::PreviewOut);
  const float clientY = y;
  y -= LiftOffset();
  bool stepHover = false, stepUpHover = false, stepDownHover = false;
  for (auto &btn : m_buttons) {
    const bool inside = !m_isDraggingProgress && btn.rect.right > 0 &&
        x >= btn.rect.left && x < btn.rect.right && y >= btn.rect.top && y < btn.rect.bottom;
    if (inside == btn.hover.Target()) continue;
    const double duration = inside ? ToolbarSpring::ButtonIn : ToolbarSpring::ButtonOut;
    btn.hover.Set(inside, now, MotionEnabled() && !m_highContrast ? duration : 0.);
    changed = true;
  }
  if ((m_compareMode || m_overlayMode) && m_compareStepRect.right > m_compareStepRect.left) {
    if (x >= m_compareStepRect.left && x < m_compareStepRect.right && y >= m_compareStepRect.top && y < m_compareStepRect.bottom) {
      stepHover = true;
      if (x >= m_compareStepUpRect.left && x < m_compareStepUpRect.right && y >= m_compareStepUpRect.top && y < m_compareStepUpRect.bottom) stepUpHover = true;
      else if (x >= m_compareStepDownRect.left && x < m_compareStepDownRect.right && y >= m_compareStepDownRect.top && y < m_compareStepDownRect.bottom) stepDownHover = true;
    }
  }
  if (!(m_compareMode || m_overlayMode)) { stepHover = stepUpHover = stepDownHover = false; }
  if (stepHover != m_compareStepHover || stepUpHover != m_compareStepUpHover || stepDownHover != m_compareStepDownHover) {
    changed = true;
    m_compareStepHover = stepHover; m_compareStepUpHover = stepUpHover; m_compareStepDownHover = stepDownHover;
  }
  // [v10.5] Animation speed capsule hover
  bool sHover = false, sUpHover = false, sDownHover = false;
  if ((m_animMode || m_slideshowMode) && m_animSpeedRect.right > m_animSpeedRect.left) {
    if (x >= m_animSpeedRect.left && x < m_animSpeedRect.right && y >= m_animSpeedRect.top && y < m_animSpeedRect.bottom) {
      sHover = true;
      if (x >= m_animSpeedUpRect.left && x < m_animSpeedUpRect.right && y >= m_animSpeedUpRect.top && y < m_animSpeedUpRect.bottom) sUpHover = true;
      else if (x >= m_animSpeedDownRect.left && x < m_animSpeedDownRect.right && y >= m_animSpeedDownRect.top && y < m_animSpeedDownRect.bottom) sDownHover = true;
    }
  }
  if (!(m_animMode || m_slideshowMode)) { sHover = sUpHover = sDownHover = false; }
  if (sHover != m_animSpeedHover || sUpHover != m_animSpeedUpHover || sDownHover != m_animSpeedDownHover) {
    changed = true;
    m_animSpeedHover = sHover; m_animSpeedUpHover = sUpHover; m_animSpeedDownHover = sDownHover;
  }
  
  const bool progHover = !IsSeekingPhoto() && (m_isDraggingProgress || HitsFrameCounter(x, clientY));
  if (!progHover) m_frameWheelRemainder = 0;
  if (progHover != m_animProgressHover) changed = true;
  m_animProgressHover = progHover;

  return changed;
}

bool Toolbar::OnClick(float x, float y, ToolbarButtonID &outId) {
  if (m_windowTooNarrow || !IsVisible()) return false;

  if (HitTest(x, y)) {
    y -= LiftOffset();
    if ((m_compareMode || m_overlayMode) && m_compareStepRect.right > m_compareStepRect.left) {
      if (x >= m_compareStepUpRect.left && x < m_compareStepUpRect.right && y >= m_compareStepUpRect.top && y < m_compareStepUpRect.bottom) {
        m_compareZoomStepPercent = (std::min)(5.0f, m_compareZoomStepPercent + 0.1f);
        outId = ToolbarButtonID::None; return true;
      }
      if (x >= m_compareStepDownRect.left && x < m_compareStepDownRect.right && y >= m_compareStepDownRect.top && y < m_compareStepDownRect.bottom) {
        m_compareZoomStepPercent = (std::max)(0.1f, m_compareZoomStepPercent - 0.1f);
        outId = ToolbarButtonID::None; return true;
      }
    }
    // [v10.5] Animation speed capsule clicks
    if ((m_animMode || m_slideshowMode) && m_animSpeedRect.right > m_animSpeedRect.left) {
      if (x >= m_animSpeedUpRect.left && x < m_animSpeedUpRect.right && y >= m_animSpeedUpRect.top && y < m_animSpeedUpRect.bottom) {
        m_animSpeedMult = (std::min)(4.0f, m_animSpeedMult + 0.25f);
        outId = ToolbarButtonID::AnimSpeedUp; return true;
      }
      if (x >= m_animSpeedDownRect.left && x < m_animSpeedDownRect.right && y >= m_animSpeedDownRect.top && y < m_animSpeedDownRect.bottom) {
        m_animSpeedMult = (std::max)(0.25f, m_animSpeedMult - 0.25f);
        outId = ToolbarButtonID::AnimSpeedDown; return true;
      }
    }
    for (auto &btn : m_buttons) {
      if (btn.rect.right > 0 && x >= btn.rect.left && x < btn.rect.right && y >= btn.rect.top && y < btn.rect.bottom) {
        outId = btn.id; return true;
      }
    }
    return true;
  }
  return false;
}

bool Toolbar::HitTest(float x, float y) {
  if (!IsInteractable()) return false;
  extern GalleryOverlay g_gallery;
  extern SettingsOverlay g_settingsOverlay;
  extern HelpOverlay g_helpOverlay;
  extern std::wstring& g_imagePath;
  
  bool isFullGridGallery = g_gallery.IsVisible() && g_gallery.GetMode() == GalleryMode::FullGrid;
  bool isWelcomeScreen = g_imagePath.empty() && !g_gallery.IsVisible();
  
  if (g_settingsOverlay.IsVisible() || g_helpOverlay.IsVisible() || isFullGridGallery || isWelcomeScreen) return false;
  
  // 1. Standard background capsule
  const float localY = y - LiftOffset();
  if (x >= m_bgRect.rect.left && x <= m_bgRect.rect.right && localY >= m_bgRect.rect.top && localY <= m_bgRect.rect.bottom) return true;
  
  if (HitsPhotoTrack(x, y)) return true;

  return false;
}

bool Toolbar::IsPointInTriggerZone(float x, float y, float winW, float winH, bool expanded) const {
  if (m_windowTooNarrow || winW <= 0.0f || winH <= 0.0f) return false;
  if (m_bgRect.rect.right <= m_bgRect.rect.left) return false;

  const float s = m_uiScale;
  const float padX = (expanded ? 56.0f : 36.0f) * s;
  const float left = (std::max)(0.0f, m_bgRect.rect.left - padX);
  const float right = (std::min)(winW, m_bgRect.rect.right + padX);

  float top = PhotoSeek::HoverTop(m_bgRect.rect.top, winH, s, expanded);
  if (!expanded) {
    top = (std::max)(top, winH * 0.45f);
  }
  top = (std::max)(0.0f, top);

  const float effectiveBottom = (std::max)(m_bgRect.rect.bottom, winH - (std::max)(0.0f, m_safeBottomInset));
  const float bottom = (std::min)(winH, effectiveBottom);

  return x >= left && x <= right && y >= top && y <= bottom;
}

bool Toolbar::MotionEnabled() const {
  return m_systemMotion && g_config.GlassUIAnimations;
}

void Toolbar::RefreshSystemMotion() {
  BOOL enabled = TRUE;
  m_systemMotion = !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) || enabled;
  HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW), 0, nullptr};
  m_highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                   (contrast.dwFlags & HCF_HIGHCONTRASTON);
  if (m_highContrast || !MotionEnabled())
    for (auto& btn : m_buttons) btn.hover.Snap(btn.hover.Target());
  if (!MotionEnabled()) {
    m_fade.Snap(m_fade.Target());
    m_railHover.Snap(m_railHover.Target());
    m_photoContent = {};
  }
}

void Toolbar::SetVisible(bool visible, bool immediate) {
  visible = visible || m_cropMode;
  const bool snap = immediate || m_cropMode || !MotionEnabled();
  if (!visible) {
    if (snap) ClearPhotoHover();
    else if (m_photoHover >= 0) OnMouseMove(-9999.f, -9999.f);
  }
  m_fade.Set(visible, QuickView::Motion::Now(),
             snap ? 0.0 : visible ? ToolbarSpring::Reveal : ToolbarSpring::Dismiss);
}

bool Toolbar::UpdateAnimation() {
  const double now = QuickView::Motion::Now();
  const bool dragChanged = m_seekPaint.Advance();
  if (!MotionEnabled()) {
    const bool changed = IsAnimating();
    for (auto& btn : m_buttons) btn.hover.Snap(btn.hover.Target());
    m_fade.Snap(m_fade.Target());
    m_railHover.Snap(m_railHover.Target());
    m_photoContent = {};
    return changed || dragChanged;
  }
  bool buttonChanged = false;
  for (auto& btn : m_buttons) buttonChanged |= btn.hover.Advance(now);
  const bool hoverChanged = m_railHover.Advance(now);
  const bool fadeChanged = m_fade.Advance(now);
  if (!HasPreview()) m_photoContent = {};
  const bool contentChanged = m_photoContent.Advance(now);
  return dragChanged || buttonChanged || hoverChanged || fadeChanged || contentChanged;
}

void Toolbar::SetLockState(bool locked) {
  for (auto &btn : m_buttons) { if (btn.id == ToolbarButtonID::LockSize) { btn.isToggled = locked; btn.iconGlyph = locked ? ToolbarIcons::Lock : ToolbarIcons::Unlock; } }
}

void Toolbar::SetExifState(bool open) {
  for (auto &btn : m_buttons) { if (btn.id == ToolbarButtonID::Exif) { btn.isToggled = open; } }
}

void Toolbar::SetRawState(bool isRaw, bool isFullDecode, bool isPaired) {
  for (auto &btn : m_buttons) { if (btn.id == ToolbarButtonID::RawToggle) { btn.isEnabled = isRaw; btn.isPaired = isRaw && isPaired; if (isRaw) { btn.isToggled = isFullDecode; } } }
}

void Toolbar::SetExtensionWarning(bool hasMismatch) {
  for (auto &btn : m_buttons) { if (btn.id == ToolbarButtonID::FixExtension) { btn.isWarning = hasMismatch; } }
}

void Toolbar::SetGamutWarningAvailable(bool available) {
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::GamutWarning) {
      btn.isEnabled = available;
      if (!available) btn.isToggled = false;
    }
  }
}

void Toolbar::SetGamutWarningActive(bool active) {
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::GamutWarning && btn.isEnabled) {
      btn.isToggled = active;
    }
  }
}

void Toolbar::SetCompareMode(bool enabled) {
  m_compareMode = enabled;
  if (!enabled) {
    m_compareHasAnim = false;
  }
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::CompareToggle) btn.isToggled = enabled;
  }
}

void Toolbar::SetCompareAnimState(bool hasAnim, bool playing) {
  m_compareHasAnim = hasAnim;
  if (m_compareMode && !m_slideshowMode) {
    m_animPlaying = playing;
    for (auto &btn : m_buttons) {
      if (btn.id == ToolbarButtonID::AnimPlayPause) {
        btn.iconGlyph = playing ? ToolbarIcons::Pause : ToolbarIcons::Play;
        btn.isToggled = playing;
      }
    }
  }
}

void Toolbar::SetCompareSyncStates(bool syncZoom, bool syncPan) {
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::CompareSyncZoom) btn.isToggled = syncZoom;
    if (btn.id == ToolbarButtonID::CompareSyncPan) btn.isToggled = syncPan;
  }
}

void Toolbar::SetCompareInfoState(bool active) {
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::CompareInfo) {
      btn.isToggled = active;
    }
  }
}

void Toolbar::SetCompareRawState(bool anyRaw, bool selectedIsRaw, bool isFullDecode) {
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::CompareRawToggle) {
      // isWarning reused as 'visible in compare' flag
      btn.isWarning = anyRaw;
      btn.isEnabled = selectedIsRaw;
      if (selectedIsRaw) { btn.isToggled = isFullDecode; }
    }
  }
}

void Toolbar::SetOverlayMode(bool enabled) {
  m_overlayMode = enabled;
}

void Toolbar::SetSlideshowMode(bool enabled, bool playing) {
  m_slideshowMode = enabled;
  m_animPlaying = playing;
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::AnimPlayPause) {
      btn.iconGlyph = playing ? ToolbarIcons::Pause : ToolbarIcons::Play;
      btn.isToggled = playing;
    }
    if (btn.id == ToolbarButtonID::SlideshowImmersiveToggle) {
      btn.isToggled = (g_config.SlideshowImmersiveMode == 1);
    }
    if (btn.id == ToolbarButtonID::AnimPrevFrame || btn.id == ToolbarButtonID::AnimNextFrame) {
      btn.isEnabled = true;
    }
  }
}

void Toolbar::SetAnimationMode(bool enabled, bool playing, bool dirtyRect, bool supportsDirtyRect) {
  if (!enabled) {
    m_totalFrames = 0;
    m_animProgressHover = false;
    m_frameWheelRemainder = 0;
  }
  m_animMode = enabled;
  m_animDirtyRect = dirtyRect;
  if (!m_slideshowMode && !m_compareMode) {
    m_animPlaying = playing;
  }
  for (auto &btn : m_buttons) {
    if (btn.id == ToolbarButtonID::AnimPlayPause && !m_slideshowMode && !m_compareMode) {
      btn.iconGlyph = playing ? ToolbarIcons::Pause : ToolbarIcons::Play;
      btn.isToggled = playing;
    }
    if (btn.id == ToolbarButtonID::AnimPrevFrame || btn.id == ToolbarButtonID::AnimNextFrame) {
      btn.isEnabled = true;
    }
    if (btn.id == ToolbarButtonID::AnimDirtyRect) {
      btn.isToggled = dirtyRect;
      btn.isEnabled = supportsDirtyRect;
    }
  }
}

void Toolbar::SetCropMode(bool enabled) {
  m_cropMode = enabled;
  if (enabled) {
    m_fade.Snap(true);
  }
}

