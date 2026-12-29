#include "pch.h"
#include "FrameClock.h"

namespace QuickView {

FrameClock frameClock;

namespace {

ComPtr<IDXGIOutput> FindOutput(HMONITOR monitor) noexcept {
    ComPtr<IDXGIFactory1> factory;
    if (!monitor || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return {};
    for (UINT a = 0; ; ++a) {
        ComPtr<IDXGIAdapter1> adapter;
        if (FAILED(factory->EnumAdapters1(a, &adapter))) break;
        for (UINT i = 0; ; ++i) {
            ComPtr<IDXGIOutput> output;
            if (FAILED(adapter->EnumOutputs(i, &output))) break;
            DXGI_OUTPUT_DESC desc{};
            if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == monitor && desc.AttachedToDesktop)
                return output;
        }
    }
    return {};
}

double DisplayPeriod(HMONITOR monitor) noexcept {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode))
        return Motion::Interval(mode.dmDisplayFrequency);
    return Motion::Interval(0);
}

// Only needed when the driver cannot provide vblank. GDI rounds values such
// as 60000/1001, so prefer the rational rate of the active path if available.
double FallbackPeriod(HMONITOR monitor, double nominal) noexcept {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    UINT32 pathCount = 0, modeCount = 0;
    if (!GetMonitorInfoW(monitor, &info) ||
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return nominal;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr)
        != ERROR_SUCCESS) return nominal;
    for (UINT32 index = 0; index < pathCount; ++index) {
        const auto& path = paths[index];
        const auto& rate = path.targetInfo.refreshRate;
        if (rate.Numerator <= rate.Denominator || !rate.Denominator) continue;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(name),
                       path.sourceInfo.adapterId, path.sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS &&
            _wcsicmp(name.viewGdiDeviceName, info.szDevice) == 0)
            return static_cast<double>(rate.Denominator) / rate.Numerator;
    }
    return nominal;
}

} // namespace

struct FrameClock::Worker {
    std::mutex mutex;
    HWND window = nullptr;
    HMONITOR monitor = nullptr;
    unsigned generation = 0;
    bool active = false;
    bool pending = false;
    bool vblank = false;
    double modeHz = 0;
    bool rebind = true;
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    ~Worker() { if (wake) CloseHandle(wake); }

    static DWORD WINAPI Entry(void* param) noexcept {
        std::unique_ptr<std::shared_ptr<Worker>> owner(static_cast<std::shared_ptr<Worker>*>(param));
        (*owner)->Run();
        return 0;
    }

    void Run() noexcept {
        ComPtr<IDXGIOutput> output;
        HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                               TIMER_MODIFY_STATE | SYNCHRONIZE);
        double period = Motion::Interval(0), due = 0, previous = 0;
        unsigned epoch = 0;
        bool early = false;
        double retryAfter = 0;
        for (;;) {
            HMONITOR target;
            bool running, resolve;
            {
                std::lock_guard lock(mutex);
                if (!window) break;
                running = active;
                target = monitor;
                resolve = active && rebind;
                if (resolve) rebind = false;
                if (epoch != generation) {
                    epoch = generation;
                    previous = due = 0;
                    early = false;
                    // Retry temporary loss on a later gesture, not on every frame.
                    if (active && !output && Motion::Now() >= retryAfter) resolve = true;
                }
            }
            if (!running) {
                WaitForSingleObject(wake, INFINITE);
                continue;
            }
            if (resolve) {
                period = DisplayPeriod(target);
                output = FindOutput(target);
                if (!output) {
                    period = FallbackPeriod(target, period);
                    retryAfter = Motion::Now() + 5.0;
                }
            }

            // Unlike DwmFlush, this waits on the specific output under the
            // window. A driver can return immediately on a disconnected output.
            if (output) {
                const HRESULT hr = output->WaitForVBlank();
                const double now = Motion::Now();
                const bool duplicate = previous > 0 && now - previous < period * 0.20;
                if (SUCCEEDED(hr) && duplicate && !early) {
                    early = true; // A single late wake does not imply a broken output.
                    continue;
                }
                early = false;
                if (FAILED(hr) || duplicate) {
                    output.Reset();
                    period = FallbackPeriod(target, period);
                    due = previous > 0 ? previous + period : now + period;
                    retryAfter = now + 5.0;
                }
            }
            if (!output) {
                const double now = Motion::Now();
                if (due == 0) due = now + period;
                if (due > now) {
                    LARGE_INTEGER delay{};
                    delay.QuadPart = -(std::max)(1LL, static_cast<long long>((due - now) * 1e7));
                    if (timer && SetWaitableTimer(timer, &delay, 0, nullptr, nullptr, FALSE)) {
                        HANDLE handles[] = {wake, timer};
                        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0) continue;
                    } else if (WaitForSingleObject(wake, static_cast<DWORD>(std::ceil((due - now) * 1000))) == WAIT_OBJECT_0) {
                        continue;
                    }
                }
                // A timer rounding a few ticks early still consumes this slot.
                due = Motion::NextDeadline(due, (std::max)(due, Motion::Now()), period);
            }

            previous = Motion::Now();
            std::lock_guard lock(mutex);
            if (window && active && !pending && generation == epoch) {
                vblank = output != nullptr;
                modeHz = 1.0 / period;
                pending = PostMessageW(window, Message, epoch, 0) != FALSE;
            }
        }
        if (timer) CloseHandle(timer);
    }
};

void FrameClock::Attach(HWND window) noexcept {
    m_window = window;
    WindowChanged();
}

void FrameClock::WindowChanged(bool displayChanged) noexcept {
    if (!m_window) return;
    const HMONITOR monitor = MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST);
    const bool rebind = displayChanged || monitor != m_monitor;
    m_monitor = monitor;
    m_visible = IsWindowVisible(m_window) && !IsIconic(m_window);
    if (!m_visible || rebind) {
        m_cadence = {};
        m_modeHz = 0;
    }
    Refresh(rebind);
}

void FrameClock::Set(MotionTrack track, bool active) noexcept {
    const unsigned next = active ? m_tracks | Bit(track) : m_tracks & ~Bit(track);
    if (m_tracks == next) return;
    if (track == MotionTrack::Hud) m_cadence = {};
    m_tracks = next;
    Refresh();
}

void FrameClock::Refresh(bool rebind) noexcept {
    const bool run = m_tracks && m_visible;
    if (!m_window || (!rebind && m_running == run)) return;
    m_running = run;
    if (run && !m_worker) {
        auto worker = std::make_shared<Worker>();
        worker->window = m_window;
        if (worker->wake) {
            auto* owner = new std::shared_ptr<Worker>(worker);
            m_thread = CreateThread(nullptr, 0, Worker::Entry, owner, 0, nullptr);
            if (m_thread) m_worker = std::move(worker);
            else delete owner;
        }
    }
    if (!m_worker) {
        if (run) SetTimer(m_window, EmergencyTimer, USER_TIMER_MINIMUM, nullptr);
        else KillTimer(m_window, EmergencyTimer);
        return;
    }
    KillTimer(m_window, EmergencyTimer);
    std::lock_guard lock(m_worker->mutex);
    m_worker->monitor = m_monitor;
    m_worker->rebind |= rebind;
    m_worker->active = run;
    ++m_worker->generation;
    SetEvent(m_worker->wake);
}

bool FrameClock::Consume(WPARAM generation) noexcept {
    if (!m_worker) return false;
    std::lock_guard lock(m_worker->mutex);
    if (!m_worker->pending) return false;
    m_worker->pending = false;
    if (!m_running || m_worker->generation != generation) return false;
    m_vblank = m_worker->vblank;
    m_modeHz = m_worker->modeHz;
    return true;
}

void FrameClock::Shutdown() noexcept {
    if (m_window) KillTimer(m_window, EmergencyTimer);
    m_window = nullptr;
    m_visible = m_running = false;
    m_tracks = 0;
    if (m_worker) {
        {
            std::lock_guard lock(m_worker->mutex);
            m_worker->window = nullptr;
            SetEvent(m_worker->wake);
        }
        // An unplugged monitor may leave a driver blocked inside WaitForVBlank.
        // The thread retains its own state until it returns and cannot post to
        // the destroyed HWND or touch a closed wake event.
        WaitForSingleObject(m_thread, 200);
        CloseHandle(m_thread);
        m_thread = nullptr;
        m_worker.reset();
    }
}

} // namespace QuickView
