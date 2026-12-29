#pragma once
#include <windows.h>
#include <memory>
#include "Motion.h"

namespace QuickView {

enum class MotionTrack : unsigned {
    Zoom, CompareView, Pan, Gallery, Toolbar, Divider, Menu, Scroll, Glow, Osd, Marquee, Decode, Hud,
    WheelResize
};

// One UI thread, one window, one outstanding frame message. The worker never
// touches view state or DirectComposition objects owned by the UI thread.
class FrameClock final {
public:
    static constexpr UINT Message = WM_APP + 66;
    static constexpr UINT_PTR EmergencyTimer = 0x514646;

    void Attach(HWND window) noexcept;
    void WindowChanged(bool displayChanged = false) noexcept;
    void Set(MotionTrack track, bool active = true) noexcept;
    bool Has(MotionTrack track) const noexcept { return (m_tracks & Bit(track)) != 0; }
    bool Consume(WPARAM generation) noexcept;
    bool EmergencyTick() const noexcept { return m_running && !m_worker; }
    void Shutdown() noexcept;
    bool SampleHud() noexcept { return m_cadence.Sample(Motion::Now()); }
    const Motion::Cadence& HudStats() const noexcept { return m_cadence; }
    double ModeHz() const noexcept { return m_modeHz; }
    bool UsingVBlank() const noexcept { return m_vblank; }

private:
    static constexpr unsigned Bit(MotionTrack track) noexcept { return 1u << static_cast<unsigned>(track); }
    void Refresh(bool rebind = false) noexcept;
    struct Worker;
    std::shared_ptr<Worker> m_worker;
    HANDLE m_thread = nullptr;
    HWND m_window = nullptr;
    HMONITOR m_monitor = nullptr;
    unsigned m_tracks = 0;
    bool m_visible = false;
    bool m_running = false;
    Motion::Cadence m_cadence;
    double m_modeHz = 0;
    bool m_vblank = false;
};

extern FrameClock frameClock;

} // namespace QuickView
