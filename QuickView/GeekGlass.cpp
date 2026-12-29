#include "pch.h"
#include "GeekGlass.h"
#include "EditState.h"
#include <cmath>

extern AppConfig g_config;

namespace QuickView::UI::GeekGlass {

void GeekGlassEngine::InitializeResources(ID2D1RenderTarget* pRT) {
    if (!pRT) return;
    
    ComPtr<ID2D1DeviceContext> pContext;
    if (FAILED(pRT->QueryInterface(IID_PPV_ARGS(&pContext)))) return;

    ComPtr<ID2D1Device> pDevice;
    pContext->GetDevice(&pDevice);
    if (pDevice && m_device.Get() == pDevice.Get() &&
        m_blurEffect && m_cropEffect && m_transformEffect &&
        m_scaleDownEffect && m_scaleUpEffect && m_colorMatrixEffect && m_shadowEffect) {
        return;
    }

    if (m_device && m_device.Get() != pDevice.Get()) {
        ReleaseResources();
    }
    m_device = pDevice;

    pContext->CreateEffect(CLSID_D2D1GaussianBlur, &m_blurEffect);
    pContext->CreateEffect(CLSID_D2D1Crop, &m_cropEffect);
    pContext->CreateEffect(CLSID_D2D12DAffineTransform, &m_transformEffect);
    pContext->CreateEffect(CLSID_D2D1Scale, &m_scaleDownEffect);
    pContext->CreateEffect(CLSID_D2D1Scale, &m_scaleUpEffect);
    pContext->CreateEffect(CLSID_D2D1ColorMatrix, &m_colorMatrixEffect);
    pContext->CreateEffect(CLSID_D2D1Shadow, &m_shadowEffect);

    if (m_blurEffect) {
        m_blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
    }
    if (m_shadowEffect) {
        m_shadowEffect->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, 12.0f);
        m_shadowEffect->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1::ColorF(0, 0, 0, 0.45f));
    }
}

void GeekGlassEngine::ReleaseResources() {
    m_device.Reset();
    m_blurEffect.Reset();
    m_cropEffect.Reset();
    m_transformEffect.Reset();
    m_scaleDownEffect.Reset();
    m_scaleUpEffect.Reset();
    m_colorMatrixEffect.Reset();
    m_shadowEffect.Reset();
    m_shadowMask.Reset();
    m_sheenBrush.Reset();
    m_borderBrush.Reset();
    m_bevelBrush.Reset();
    m_baseTintBrush.Reset();
    m_shadowClipGeometry.Reset();
    m_shadowLayer.Reset();
    m_currentBounds = {};
}

void GeekGlassEngine::CreateOrUpdateBrushes(ID2D1RenderTarget* pRT, const GeekGlassConfig& config) {
    float width = config.panelBounds.right - config.panelBounds.left;
    float height = config.panelBounds.bottom - config.panelBounds.top;
    
    const auto& r = config.panelBounds;
    const bool light = config.theme == ThemeMode::Light;
    const bool sizeChanged = width != m_currentBounds.right - m_currentBounds.left ||
                             height != m_currentBounds.bottom - m_currentBounds.top;
    const bool shapeChanged = sizeChanged || config.cornerRadius != m_currentCornerRadius;
    const bool changeShadow = shapeChanged || (config.shadowOpacity > 0.005f) != (m_currentShadowOpacity > 0.005f);
    const bool changeFilm = !m_baseTintBrush || config.theme != m_currentTheme ||
        config.surface != m_currentSurface || config.opacity != m_currentDensity ||
        config.tintAlpha != m_currentTintAlpha || config.tintProfile != m_currentTintProfile ||
        (config.tintProfile == 1 && (config.customTintColor.r != m_currentCustomTintColor.r ||
         config.customTintColor.g != m_currentCustomTintColor.g || config.customTintColor.b != m_currentCustomTintColor.b));

    auto gradient = [&](const auto& stops, ComPtr<ID2D1LinearGradientBrush>& brush) {
        ComPtr<ID2D1GradientStopCollection> collection;
        brush.Reset();
        if (SUCCEEDED(pRT->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()),
                                                       D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection))) {
            pRT->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(), D2D1::Point2F(1.0f, 0.0f)), collection.Get(), &brush);
        }
    };

    if (changeFilm) {
        std::array<D2D1_GRADIENT_STOP, kBand.size()> stops{};
        for (size_t i = 0; i < kBand.size(); ++i) {
            const auto& band = kBand[i];
            stops[i] = {band.position, FilmColor(light, config.surface, config.opacity, config.tintAlpha,
                config.tintProfile == 1 ? &config.customTintColor : nullptr,
                D2D1::ColorF(light ? band.day : band.night))};
        }
        gradient(stops, m_baseTintBrush);
    }

    if (shapeChanged || config.scale != m_currentScale || !m_sheenBrush) {
        // Keep the strongest reflections near the rim. Large panels get the
        // same highlight depth in DIPs as the small toolbar and toast.
        const float band = std::min(1.0f, 48.0f * config.scale / std::max(height, 1.0f));
        const std::array<D2D1_GRADIENT_STOP, 7> sheen{{
            {0.0f, D2D1::ColorF(0xFFFFFF, 0.68f)},
            {0.043f * band, D2D1::ColorF(0xE1F6FF, 0.30f)},
            {0.18f * band, D2D1::ColorF(0xE6F4FF, kMaxInteriorSheen)},
            {0.48f, D2D1::ColorF(0xD4DCFF, 0.0f)},
            {1.0f - 0.18f * band, D2D1::ColorF(0xC1CCFF, 0.02f)},
            {1.0f - 0.045f * band, D2D1::ColorF(0xB4BDF9, 0.14f)},
            {1.0f, D2D1::ColorF(0xB9E9FF, 0.30f)}
        }};
        gradient(sheen, m_sheenBrush);
    }
    if (config.theme != m_currentTheme || !m_borderBrush || !m_bevelBrush) {
        const std::array<D2D1_GRADIENT_STOP, 5> rim{{
            {0.00f, D2D1::ColorF(0xEDFFFF, 0.96f)},
            {0.22f, D2D1::ColorF(0xA7EAFF, 0.64f)},
            {0.51f, D2D1::ColorF(0xA7B9E7, 0.26f)},
            {0.80f, D2D1::ColorF(0xD5C0FF, 0.62f)},
            {1.00f, D2D1::ColorF(0xF1F7FF, 0.88f)}
        }};
        const std::array<D2D1_GRADIENT_STOP, 4> bevel{{
            {0.00f, D2D1::ColorF(0xFFFFFF, 0.88f)},
            {0.40f, D2D1::ColorF(0xD4F6FF, 0.20f)},
            {0.81f, D2D1::ColorF(0x8A94CE, 0.10f)},
            {1.00f, D2D1::ColorF(0x203052, light ? 0.28f : 0.46f)}
        }};
        gradient(rim, m_borderBrush);
        gradient(bevel, m_bevelBrush);
    }
    auto position = [&](ID2D1LinearGradientBrush* brush, float vertical, float opacity) {
        if (!brush) return;
        // Specify the projected contributions of width and height so even a
        // very wide, short toolbar has a visible diagonal reflection.
        const float a = (1.0f - vertical) / std::max(1.0f, width);
        const float b = vertical / std::max(1.0f, height);
        const float d = a * a + b * b;
        brush->SetStartPoint(D2D1::Point2F(r.left, r.top));
        brush->SetEndPoint(D2D1::Point2F(r.left + a / d, r.top + b / d));
        brush->SetOpacity(opacity * config.visibility);
    };
    const float shine = std::min(1.0f, config.specularOpacity * 4.0f);
    position(m_baseTintBrush.Get(), 0.14f, 1.0f);
    position(m_sheenBrush.Get(), 1.0f, shine);
    position(m_borderBrush.Get(), 0.28f, light ? 0.80f : 0.92f);
    position(m_bevelBrush.Get(), 1.0f, shine);

    m_currentTheme = config.theme;
    m_currentSurface = config.surface;
    m_currentDensity = config.opacity;
    m_currentScale = config.scale;
    m_currentTintProfile = config.tintProfile;
    m_currentCustomTintColor = config.customTintColor;
    m_currentTintAlpha = config.tintAlpha;
    m_currentShadowOpacity = config.shadowOpacity;
    m_currentCornerRadius = config.cornerRadius;
    m_currentBounds = r;
    if (!changeShadow) return;

    // 5. [GPU Performance Boost] Pre-record Shadow Mask (Off-screen)
    // Recorded only if shadow is enabled to save GPU cycles on static panels.
    ComPtr<ID2D1DeviceContext> pContext;
    pRT->QueryInterface(IID_PPV_ARGS(&pContext));
    if (pContext) {
      if (config.shadowOpacity > 0.005f) {
        ComPtr<ID2D1Device> pDevice;
      pContext->GetDevice(&pDevice);
      if (pDevice) {
        ComPtr<ID2D1DeviceContext> tempDC;
        pDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &tempDC);
        if (tempDC) {
          float dpiX, dpiY;
          pContext->GetDpi(&dpiX, &dpiY);
          tempDC->SetDpi(dpiX, dpiY);

          m_shadowMask.Reset();
          tempDC->CreateCommandList(&m_shadowMask);
          tempDC->SetTarget(m_shadowMask.Get());

          tempDC->BeginDraw();
          tempDC->Clear(D2D1::ColorF(0, 0, 0, 0));
          ComPtr<ID2D1SolidColorBrush> maskBrush;
          tempDC->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1.0f),
                                        &maskBrush);

          // Record in local space (0, 0, width, height) for maximum performance
          // and stability
          D2D1_ROUNDED_RECT localRect =
              D2D1::RoundedRect(D2D1::RectF(0, 0, width, height),
                                config.cornerRadius, config.cornerRadius);
          tempDC->FillRoundedRectangle(localRect, maskBrush.Get());
          tempDC->EndDraw();
          m_shadowMask->Close();

          // [Geek Upgrade] Hollow Shadow Clip Construction
          // We create a geometry representing the "Exterior" of the panel
          // This ensures the shadow doesn't bleed into the semi-transparent panel interior.
          ComPtr<ID2D1Factory> factory;
          pRT->GetFactory(&factory);
          if (factory) {
            ComPtr<ID2D1RoundedRectangleGeometry> roundedGeom;
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(0, 0, width, height), config.cornerRadius, config.cornerRadius);
            factory->CreateRoundedRectangleGeometry(&rr, &roundedGeom);
            
            ComPtr<ID2D1RectangleGeometry> outerRect;
            float m = 120.0f; // Safe margin for diffusion
            factory->CreateRectangleGeometry(D2D1::RectF(-m, -m, width + m, height + m), &outerRect);
            
            m_shadowClipGeometry.Reset();
            ID2D1Geometry* geometries[] = { outerRect.Get(), roundedGeom.Get() };
            // Use ALTERNATE fill mode: Huge Rect XOR Rounded Rect = Hollow Rect
            ComPtr<ID2D1GeometryGroup> group;
            if (SUCCEEDED(factory->CreateGeometryGroup(D2D1_FILL_MODE_ALTERNATE, geometries, 2, &group))) {
                m_shadowClipGeometry = group;
            }
          }
        }
      }
      } else {
        m_shadowMask.Reset();
        m_shadowClipGeometry.Reset();
      }
    }
}

D2D1_COLOR_F GetSurfaceColor(const GeekGlassConfig& config) {
    return SurfaceColor(config.theme == ThemeMode::Light, config.surface, config.opacity,
        config.enableGeekGlass ? config.tintAlpha : 0.0f,
        config.tintProfile == 1 ? &config.customTintColor : nullptr);
}

static void DrawOutline(ID2D1RenderTarget* target, const GeekGlassConfig& config) {
    if (!g_config.GlassShowBorders || config.strokeWeight <= 0.0f) return;
    const bool light = config.theme == ThemeMode::Light;
    const bool toast = config.surface == Surface::Toast;
    const float alpha = toast ? (light ? 0.26f : 0.38f) : 0.16f;
    ComPtr<ID2D1SolidColorBrush> brush;
    target->CreateSolidColorBrush(D2D1::ColorF(light ? 0x101824 : 0xFFFFFF, alpha * config.visibility), &brush);
    if (brush) target->DrawRoundedRectangle(D2D1::RoundedRect(config.panelBounds, config.cornerRadius,
        config.cornerRadius), brush.Get(), config.strokeWeight);
}

void DrawPlainPanel(ID2D1RenderTarget* target, const GeekGlassConfig& config) {
    if (!target || config.visibility <= 0.005f) return;
    ComPtr<ID2D1SolidColorBrush> brush;
    target->CreateSolidColorBrush(GetSurfaceColor(config), &brush);
    if (!brush) return;
    brush->SetOpacity(config.visibility);
    target->FillRoundedRectangle(D2D1::RoundedRect(config.panelBounds, config.cornerRadius, config.cornerRadius), brush.Get());
    DrawOutline(target, config);
}

void GeekGlassEngine::DrawGeekGlassPanel(ID2D1RenderTarget* pRT, const GeekGlassConfig& config) {
    if (!pRT || config.visibility <= 0.005f) return;
    if (!config.enableGeekGlass) {
        DrawPlainPanel(pRT, config);
        return;
    }

    ComPtr<ID2D1DeviceContext> pContext;
    pRT->QueryInterface(IID_PPV_ARGS(&pContext));
    if (config.track == RenderTrack::TrackA_CommandList) InitializeResources(pRT);
    const auto roundedRect = D2D1::RoundedRect(config.panelBounds, config.cornerRadius, config.cornerRadius);
    CreateOrUpdateBrushes(pRT, config);

    // 1. Hardware Accelerated Drop Shadow (GPU Shadow Mask Branch)
    // Only drawn for Track A (internal compositing). Track B (DWM windows) uses
    // OS-native shadows.
    const float shadowDensity = config.surface == Surface::Toast ? 0.60f + 0.40f * config.opacity : config.opacity;
    if (pContext && m_shadowEffect && m_shadowMask &&
        config.track == RenderTrack::TrackA_CommandList &&
        shadowDensity > 0.15f && config.shadowOpacity > 0.005f) {
      // [Performance Optimization] Direct GPU Draw
      
      // RESTORE: Essential parameters that were missing in previous edit
      m_shadowEffect->SetInput(0, m_shadowMask.Get());
      
      float shadowMasterAlpha = config.shadowOpacity * shadowDensity * config.visibility;
      if (config.theme == ThemeMode::Light) shadowMasterAlpha *= 0.6f;
      m_shadowEffect->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1::ColorF(0, 0, 0, shadowMasterAlpha));

      // Offset (2.0, 3.0) for depth
      D2D1_POINT_2F shadowPos = D2D1::Point2F(config.panelBounds.left + 2.0f,
                                              config.panelBounds.top + 3.0f);
      
      // Diffusion Scaling: Adjust blur radius for DPI
      float dpiX, dpiY;
      pContext->GetDpi(&dpiX, &dpiY);
      float s = dpiX / 96.0f;
      m_shadowEffect->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, 12.0f * s);

      // Hollow Shadow Clipping: Exclude the panel interior
      if (m_shadowClipGeometry) {
          if (!m_shadowLayer) pContext->CreateLayer(&m_shadowLayer);
          
          D2D1_LAYER_PARAMETERS params = D2D1::LayerParameters();
          params.geometricMask = m_shadowClipGeometry.Get();
          params.maskTransform = D2D1::Matrix3x2F::Translation(config.panelBounds.left, config.panelBounds.top);
          
          pContext->PushLayer(params, m_shadowLayer.Get());
          pContext->DrawImage(m_shadowEffect.Get(), shadowPos, D2D1_INTERPOLATION_MODE_LINEAR);
          pContext->PopLayer();
      } else {
          pContext->DrawImage(m_shadowEffect.Get(), shadowPos, D2D1_INTERPOLATION_MODE_LINEAR);
      }
    }

    if (pContext && config.enableGeekGlass && config.track == RenderTrack::TrackA_CommandList && 
        config.pBackgroundCommandList && m_blurEffect && m_cropEffect && m_transformEffect &&
        m_scaleDownEffect && m_scaleUpEffect && m_colorMatrixEffect) {
        
        float dpiX, dpiY;
        pRT->GetDpi(&dpiX, &dpiY);
        float effectiveSigma = config.blurStandardDeviation * (dpiX / 96.0f);
        float downscale = 0.25f; 
        
        // --- Stability Optimization: Input Padding ---
        // We slightly expand the sampling area to prevent unblurred background 
        // from leaking into the glass panel during rapid scaling/motion.
        m_transformEffect->SetInput(0, config.pBackgroundCommandList);
        m_transformEffect->SetValue(D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX, config.backgroundTransform);

        // Phase 2 Optimization: Crop to screen space *first* before blurring to prevent blurring the entire multi-megapixel background image.
        // Add a safety buffer to the crop to handle sub-pixel alignment issues and blur bleed.
        float bleed = effectiveSigma * 3.0f;
        D2D1_VECTOR_4F crop = { config.panelBounds.left - bleed, config.panelBounds.top - bleed, config.panelBounds.right + bleed, config.panelBounds.bottom + bleed };
        m_cropEffect->SetInputEffect(0, m_transformEffect.Get());
        m_cropEffect->SetValue(D2D1_CROP_PROP_RECT, crop);

        m_scaleDownEffect->SetInputEffect(0, m_cropEffect.Get());
        m_scaleDownEffect->SetValue(D2D1_SCALE_PROP_SCALE, D2D1::Vector2F(downscale, downscale));
        // [Optimization] Use NEAREST_NEIGHBOR for downscaling to save bandwidth. 
        // Subsequent Gaussian Blur targets high-frequency noise, making LINEAR interpolation redundant.
        m_scaleDownEffect->SetValue(D2D1_SCALE_PROP_INTERPOLATION_MODE, D2D1_SCALE_INTERPOLATION_MODE_NEAREST_NEIGHBOR);

        m_blurEffect->SetInputEffect(0, m_scaleDownEffect.Get());
        m_blurEffect->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, effectiveSigma * downscale); // Absolute radius in screen-space

        // [Jewelry-grade Saturation Boost]
        float sat = 1.35f; float r = 0.2126f; float g = 0.7152f; float b = 0.0722f;
        D2D1_MATRIX_5X4_F satM = D2D1::Matrix5x4F(
            r*(1-sat)+sat, r*(1-sat), r*(1-sat), 0, 
            g*(1-sat), g*(1-sat)+sat, g*(1-sat), 0, 
            b*(1-sat), b*(1-sat), b*(1-sat)+sat, 0, 
            0, 0, 0, config.visibility, // Frost filters image detail; the film controls density.
            0, 0, 0, 0
        );
        
        m_colorMatrixEffect->SetInputEffect(0, m_blurEffect.Get());
        m_colorMatrixEffect->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, satM);

        m_scaleUpEffect->SetInputEffect(0, m_colorMatrixEffect.Get());
        m_scaleUpEffect->SetValue(D2D1_SCALE_PROP_SCALE, D2D1::Vector2F(1.0f/downscale, 1.0f/downscale));
        m_scaleUpEffect->SetValue(D2D1_SCALE_PROP_INTERPOLATION_MODE, D2D1_SCALE_INTERPOLATION_MODE_LINEAR);

        // Zero-Allocation Clipping Optimization: Instead of PushLayer, we render the final effect via an ImageBrush
        ComPtr<ID2D1Image> pFinalImage;
        m_scaleUpEffect->GetOutput(&pFinalImage);
        ComPtr<ID2D1ImageBrush> pImageBrush;
        
        D2D1_IMAGE_BRUSH_PROPERTIES imageBrushProps = D2D1::ImageBrushProperties(
            config.panelBounds,
            D2D1_EXTEND_MODE_CLAMP,
            D2D1_EXTEND_MODE_CLAMP,
            D2D1_INTERPOLATION_MODE_LINEAR
        );

        // Compensate for ImageBrush mapping sourceRect top-left to (0,0)
        D2D1_BRUSH_PROPERTIES brushProps = D2D1::BrushProperties(
            1.0f,
            D2D1::Matrix3x2F::Translation(config.panelBounds.left, config.panelBounds.top)
        );

        if (pContext && SUCCEEDED(pContext->CreateImageBrush(pFinalImage.Get(), &imageBrushProps, &brushProps, &pImageBrush))) {
            pRT->FillRoundedRectangle(roundedRect, pImageBrush.Get());
        }
    }

    // The same protected film covers a GPU blur, DWM acrylic or a missing effect.
    if (!m_baseTintBrush) {
        DrawPlainPanel(pRT, config);
        return;
    }
    pRT->FillRoundedRectangle(roundedRect, m_baseTintBrush.Get());
    DrawHighlights(pRT, config);
}

void GeekGlassEngine::DrawGeekGlassToppings(ID2D1RenderTarget* pRT, const GeekGlassConfig& config) {
    if (!pRT || !config.enableGeekGlass || config.visibility <= 0.005f) return;
    InitializeResources(pRT);
    CreateOrUpdateBrushes(pRT, config);
    DrawHighlights(pRT, config);
}

void GeekGlassEngine::DrawHighlights(ID2D1RenderTarget* pRT, const GeekGlassConfig& config) {
    const auto panel = D2D1::RoundedRect(config.panelBounds, config.cornerRadius, config.cornerRadius);
    if (m_sheenBrush) pRT->FillRoundedRectangle(panel, m_sheenBrush.Get());
    if (!g_config.GlassShowBorders || config.strokeWeight <= 0.0f) return;

    const float stroke = config.strokeWeight;
    if (config.theme == ThemeMode::Light) DrawOutline(pRT, config);
    if (m_borderBrush) pRT->DrawRoundedRectangle(panel, m_borderBrush.Get(), stroke);

    if (m_bevelBrush) {
        const float inset = stroke * 0.80f;
        const auto& r = config.panelBounds;
        const auto inside = D2D1::RectF(r.left + inset, r.top + inset, r.right - inset, r.bottom - inset);
        const float corner = std::max(0.0f, config.cornerRadius - inset);
        pRT->DrawRoundedRectangle(D2D1::RoundedRect(inside, corner, corner), m_bevelBrush.Get(), stroke * 0.7f);
    }
}

GeekGlassConfig GetGlobalThemeConfig(Surface role, D2D1_RECT_F bounds, float radius, float scale) {
    GeekGlassConfig config;
    config.enableGeekGlass = g_config.EnableGeekGlass;
    config.theme = IsLightThemeActive() ? ThemeMode::Light : ThemeMode::Dark;
    config.blurStandardDeviation = g_config.GlassBlurSigma * scale;
    config.tintAlpha = g_config.GlassTintAlpha;
    config.specularOpacity = g_config.GlassSpecularOpacity;
    config.shadowOpacity = g_config.GlassShadowOpacity;
    config.surface = role;
    config.scale = scale;
    config.panelBounds = bounds;
    const float density = role == Surface::Toast ? g_config.GlassOsdOpacity :
                          role == Surface::Modal ? g_config.GlassModalsOpacity :
                          role == Surface::Menu ? g_config.GlassMenusOpacity : g_config.GlassPanelsOpacity;
    config.opacity = std::clamp(density / 100.0f, 0.0f, 1.0f);
    config.tintProfile = g_config.GlassTintProfile;
    config.customTintColor = D2D1::ColorF(g_config.GlassCustomTintR, g_config.GlassCustomTintG, g_config.GlassCustomTintB);
    config.cornerRadius = radius;
    config.track = RenderTrack::TrackA_CommandList;
    config.strokeWeight = g_config.GetVectorStrokeWeight();
    return config;
}

} // namespace QuickView::UI::GeekGlass
