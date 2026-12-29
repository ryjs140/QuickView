#pragma once
#include "pch.h"
#include "GlassContrast.h"
#include <d2d1_3.h>
#include <d2d1effects.h>
#include <wrl/client.h>

namespace QuickView::UI::GeekGlass {

    using Microsoft::WRL::ComPtr;

    // Track definition for dual-track hardware rendering
    enum class RenderTrack {
        TrackA_CommandList, // Zero-copy blur using ID2D1CommandList
        TrackB_DWM          // System DWM acrylic blur via SetWindowCompositionAttribute
    };

    // UI Theme Mode
    enum class ThemeMode {
        Light,
        Dark
    };

    // Configuration structure defining visual attributes for the glass effect
    struct GeekGlassConfig {
        RenderTrack track = RenderTrack::TrackA_CommandList;
        ThemeMode theme = ThemeMode::Dark;
        Surface surface = Surface::Panel;
        float scale = 1.0f;
        float visibility = 1.0f; // Transition alpha is independent of material density.
        
        bool enableGeekGlass = true;              // Turn off for high performance
        
        D2D1_RECT_F panelBounds = {};       // Layout area for the glass panel
        float cornerRadius = 8.0f;          // Radius for the rounded corners
        float blurStandardDeviation = 15.0f;// Blur radius (primarily for Track A)

        // Background capture for Track A.
        ID2D1CommandList* pBackgroundCommandList = nullptr; 
        D2D1_MATRIX_3X2_F backgroundTransform = D2D1::Matrix3x2F::Identity(); 
        
        // Material density selected for this surface
        float opacity = 1.0f; 

        // Material parameters (driven by ThemePreset or user sliders)
        float tintAlpha = 0.65f;            // Base tint layer opacity (floor: 5%)
        float specularOpacity = 0.15f;      // Diagonal highlight intensity (0.0 - 0.5)
        float shadowOpacity = 0.45f;        // GPU shadow intensity (0.0 - 1.0)

        // Smart lighting: background luminance for specular suppression
        // Set by caller (e.g. from EstimateCanvasLuminance). -1.0 = not available.
        float backgroundLuminance = -1.0f;

        int tintProfile = 0; // 0=Auto, 1=Custom
        D2D1_COLOR_F customTintColor = D2D1::ColorF(0.5f, 0.5f, 0.5f, 0.65f); // Used if tintProfile == 1

        float strokeWeight = 1.0f;          // Vector stroke weight (1.0 or 1.5)
    };

    // The unified rendering engine for Geek Glass
    class GeekGlassEngine {
    public:
        // Use component design to allow life cycle management by UIRenderer / ContextMenu
        GeekGlassEngine() = default;
        ~GeekGlassEngine() { ReleaseResources(); }

        // Initializes shared resources (effects). Call once after device creation.
        void InitializeResources(ID2D1RenderTarget* pRT);
        void ReleaseResources();

        // Performs the unified effect composition: 
        // Background Blur + Diagonal Gradient Tint + 1px Physical Highlight Bevel
        void DrawGeekGlassPanel(ID2D1RenderTarget* pRT, const GeekGlassConfig& config);

        // Used by the pinned filmstrip, which has a separate opaque background.
        void DrawGeekGlassToppings(ID2D1RenderTarget* pRT, const GeekGlassConfig& config);

    private:
        // Caches brushes based on dimensions to avoid constant recreation overhead
        void CreateOrUpdateBrushes(ID2D1RenderTarget* pRT, const GeekGlassConfig& config);
        void DrawHighlights(ID2D1RenderTarget* pRT, const GeekGlassConfig& config);

        ComPtr<ID2D1Device> m_device;
        ComPtr<ID2D1Effect> m_blurEffect;
        ComPtr<ID2D1Effect> m_cropEffect;
        ComPtr<ID2D1Effect> m_transformEffect;
        ComPtr<ID2D1Effect> m_scaleDownEffect;
        ComPtr<ID2D1Effect> m_scaleUpEffect;
        ComPtr<ID2D1Effect> m_colorMatrixEffect;
        ComPtr<ID2D1Effect> m_shadowEffect;
        ComPtr<ID2D1CommandList> m_shadowMask;

        ComPtr<ID2D1LinearGradientBrush> m_sheenBrush;
        ComPtr<ID2D1LinearGradientBrush> m_borderBrush;
        ComPtr<ID2D1LinearGradientBrush> m_bevelBrush;
        ComPtr<ID2D1LinearGradientBrush> m_baseTintBrush;
        ComPtr<ID2D1Geometry> m_shadowClipGeometry;
        ComPtr<ID2D1Layer> m_shadowLayer;

        // Validation states
        ThemeMode m_currentTheme = ThemeMode::Dark;
        int m_currentTintProfile = 0;
        D2D1_COLOR_F m_currentCustomTintColor = {};
        float m_currentTintAlpha = 0.65f;
        Surface m_currentSurface = Surface::Panel;
        float m_currentDensity = -1.0f;
        float m_currentScale = 1.0f;
        float m_currentShadowOpacity = 0.45f;
        float m_currentCornerRadius = 8.0f;
        D2D1_RECT_F m_currentBounds = {};
    };
    
    // Global helper to map AppConfig (from EditState.h) to GeekGlassConfig
    GeekGlassConfig GetGlobalThemeConfig(Surface role, D2D1_RECT_F bounds, float radius, float scale);
    D2D1_COLOR_F GetSurfaceColor(const GeekGlassConfig& config);
    inline D2D1_COLOR_F GetSurfaceColor(Surface role) {
        return GetSurfaceColor(GetGlobalThemeConfig(role, {}, 0.0f, 1.0f));
    }
    void DrawPlainPanel(ID2D1RenderTarget* target, const GeekGlassConfig& config);

} // namespace QuickView::UI::GeekGlass
