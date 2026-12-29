#pragma once
#include <string>
#include <d2d1.h>
#include <d2d1helper.h>
#include "ImageTypes.h"

#include "EditState.h"
#include "Motion.h"
extern AppConfig g_config;

extern void RequestRepaint(QuickView::PaintLayer layer);

enum class OSDPosition { Bottom, Top, TopRight };
enum class OSDMark { None, Success, Failure, FirstImage, LastImage };

struct PersistentTaskInfo {
    bool IsActive = false;
    std::wstring Message;
    D2D1_COLOR_F Color = D2D1::ColorF(1.0f, 0.85f, 0.2f);
    OSDPosition Position = OSDPosition::Bottom;
    float Progress = 0.0f;
};

struct OSDState {
    std::wstring Message;
    std::wstring MessageLeft;  // For compare mode
    std::wstring MessageRight; // For compare mode
    bool IsCompareOSD = false;
    static constexpr UINT_PTR TimerId = 994;
    OSDMark Mark = OSDMark::None;
    double StartTime = 0;
    DWORD Duration = 1000;
    bool IsError = false;
    bool IsWarning = false;
    D2D1_COLOR_F CustomColor = D2D1::ColorF(D2D1::ColorF::Black, 0.0f);
    OSDPosition Position = OSDPosition::Bottom;
    float Progress = -1.0f; // -1.0f = no progress bar, [0.0f, 1.0f] = active glow underline

    // Long-running persistent task (e.g. AI Super-Resolution progress)
    PersistentTaskInfo PersistentTask;

    void Show(HWND hwnd, const std::wstring& msg, bool error = false, bool warning = false, D2D1_COLOR_F color = D2D1::ColorF(D2D1::ColorF::White), OSDPosition pos = OSDPosition::Bottom, DWORD durationMs = 1000,
              float progress = -1.0f, OSDMark mark = OSDMark::None) {
        if (!g_config.ShowOSD) return;
        Message = msg;
        Mark = mark;
        IsCompareOSD = false;
        StartTime = QuickView::Motion::Now();
        IsError = error;
        IsWarning = warning;
        CustomColor = color;
        Position = pos;
        Duration = durationMs;
        Progress = progress;
        if (hwnd) {
            SetTimer(hwnd, TimerId, Duration - FadeMs(), nullptr);
            RequestRepaint(QuickView::PaintLayer::Dynamic);
        }
    }

    void ClearTransientFlags() {
        Mark = OSDMark::None;
        IsCompareOSD = false;
        IsError = false;
        IsWarning = false;
    }

    void StartPersistentTask(HWND hwnd, const std::wstring& msg, D2D1_COLOR_F color = D2D1::ColorF(1.0f, 0.85f, 0.2f), OSDPosition pos = OSDPosition::Bottom, float initialProgress = 0.0f) {
        if (!g_config.ShowOSD) {
            PersistentTask.IsActive = false;
            PersistentTask.Message.clear();
            PersistentTask.Progress = -1.0f;
            return;
        }
        PersistentTask.IsActive = true;
        PersistentTask.Message = msg;
        PersistentTask.Color = color;
        PersistentTask.Position = pos;
        PersistentTask.Progress = initialProgress;

        Show(hwnd, msg, false, false, color, pos, 60000, initialProgress);
    }

    void UpdatePersistentTaskProgress(HWND hwnd, float progress) {
        if (!g_config.ShowOSD || !PersistentTask.IsActive) return;
        PersistentTask.Progress = progress;
        // If transient OSD expired or currently showing persistent task, update live progress
        if (!IsTransientActive()) {
            Progress = progress;
        }
        if (hwnd) {
            RequestRepaint(QuickView::PaintLayer::Dynamic);
        }
    }

    void UpdatePersistentTask(HWND hwnd, const std::wstring& msg, float progress = -1.0f) {
        if (!g_config.ShowOSD) return;
        PersistentTask.IsActive = true;
        PersistentTask.Message = msg;
        if (progress >= 0.0f) {
            PersistentTask.Progress = progress;
        }
        Message = msg;
        ClearTransientFlags();
        CustomColor = PersistentTask.Color;
        Position = PersistentTask.Position;
        Duration = 60000;
        if (progress >= 0.0f) {
            Progress = progress;
        }
        StartTime = QuickView::Motion::Now();
        if (hwnd) {
            SetTimer(hwnd, TimerId, Duration - FadeMs(), nullptr);
            RequestRepaint(QuickView::PaintLayer::Dynamic);
        }
    }

    void EndPersistentTask(HWND hwnd, const std::wstring& completionMsg = L"", bool error = false, D2D1_COLOR_F color = D2D1::ColorF(0.4f, 1.0f, 0.4f), DWORD durationMs = 2000,
                           OSDMark mark = OSDMark::None) {
        PersistentTask.IsActive = false;
        PersistentTask.Progress = -1.0f;
        if (!completionMsg.empty() && g_config.ShowOSD) {
            Show(hwnd, completionMsg, error, false, color, OSDPosition::Bottom, durationMs, -1.0f, mark);
        } else {
            Message.clear();
            ClearTransientFlags();
            Progress = -1.0f;
            if (hwnd) RequestRepaint(QuickView::PaintLayer::Dynamic);
        }
    }

    void SetProgress(HWND hwnd, float progress) {
        if (PersistentTask.IsActive) {
            UpdatePersistentTaskProgress(hwnd, progress);
        } else {
            Progress = progress;
            if (hwnd) {
                RequestRepaint(QuickView::PaintLayer::Dynamic);
            }
        }
    }

    void ShowCompare(HWND hwnd, const std::wstring& left, const std::wstring& right, D2D1_COLOR_F color = D2D1::ColorF(D2D1::ColorF::White), DWORD durationMs = 1000) {
        if (!g_config.ShowOSD) return;
        MessageLeft = left;
        MessageRight = right;
        Message = L"COMPARE"; // Dummy to trigger visibility
        Mark = OSDMark::None;
        IsCompareOSD = true;
        StartTime = QuickView::Motion::Now();
        IsError = false;
        IsWarning = false;
        CustomColor = color;
        Position = OSDPosition::Bottom;
        Duration = durationMs;
        Progress = -1.0f;
        if (hwnd) {
            SetTimer(hwnd, TimerId, Duration - FadeMs(), nullptr);
            RequestRepaint(QuickView::PaintLayer::Dynamic);
        }
    }

    DWORD FadeMs() const {
        return g_config.GlassUIAnimations && !PersistentTask.IsActive ? (std::min)(Duration / 3, 140UL) : 0;
    }

    double RemainingMs() const {
        return Duration - (QuickView::Motion::Now() - StartTime) * 1000.0;
    }

    bool IsTransientActive() const {
        return (!Message.empty() || IsCompareOSD) && RemainingMs() > 0;
    }

    bool IsFading() const {
        return FadeMs() != 0 && RemainingMs() <= FadeMs();
    }

    float Opacity() const {
        const DWORD fade = FadeMs();
        if (!fade) return 1.0f;
        const float t = std::clamp(static_cast<float>(RemainingMs() / fade), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    bool IsVisible() const {
        if (!g_config.ShowOSD) return false;
        if (PersistentTask.IsActive) return true;
        return IsTransientActive();
    }

    // A transient status mark must never leak into resumed task progress.
    OSDMark GetActiveState(std::wstring& outMsg, float& outProgress, D2D1_COLOR_F& outColor, OSDPosition& outPos, bool& outIsCompare) const {
        if (IsTransientActive()) {
            outMsg = Message;
            outProgress = Progress;
            outColor = CustomColor;
            if (outColor.a == 0.0f) {
                if (IsError) outColor = D2D1::ColorF(D2D1::ColorF::Red);
                else if (IsWarning) outColor = D2D1::ColorF(D2D1::ColorF::Yellow);
                else outColor = D2D1::ColorF(D2D1::ColorF::White);
            }
            outPos = Position;
            outIsCompare = IsCompareOSD;
            return Mark;
        } else if (PersistentTask.IsActive) {
            outMsg = PersistentTask.Message;
            outProgress = PersistentTask.Progress;
            outColor = PersistentTask.Color;
            outPos = PersistentTask.Position;
            outIsCompare = false;
        } else {
            outMsg.clear();
            outProgress = -1.0f;
            outColor = D2D1::ColorF(D2D1::ColorF::White);
            outPos = OSDPosition::Bottom;
            outIsCompare = false;
        }
        return OSDMark::None;
    }
};
