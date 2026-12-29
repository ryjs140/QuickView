#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace QuickView::Gallery {
constexpr uint64_t HeavyBytes = 12ull * 1024 * 1024;
inline bool CanDecodeFast(uint64_t bytes, int64_t pixels, std::wstring_view format) {
    if (bytes >= HeavyBytes || pixels <= 0 || pixels > 32000000)
        return false;
    return format == L"JPEG" || format == L"WebP" || (format == L"PNG" && pixels <= 4000000);
}

inline unsigned FastWorkers(unsigned cores) { return std::clamp(cores / 4, 1u, 3u); }

inline int TargetPixels(float physicalEdge, bool moving) {
    return moving                ? 80
           : physicalEdge <= 96  ? 96
           : physicalEdge <= 128 ? 128
           : physicalEdge <= 192 ? 192
           : physicalEdge <= 256 ? 256
           : physicalEdge <= 300 ? 300
                                 : 384;
}

struct Range {
    int begin, end;
};
inline Range Visible(int count, int columns, float offset, float extent, float step) {
    if (step <= 0)
        return {0, count};
    // Include boundary cells. The drawing pass performs exact clipping.
    int first = std::max(0, static_cast<int>(std::floor(offset / step)) - 1);
    int last = std::max(0, static_cast<int>(std::ceil((offset + extent) / step)) + 1);
    return {std::min(count, first * columns), std::min(count, last * columns)};
}

// During a filmstrip/grid morph, cell X can jump back at a column wrap.
// The left and right edges of successive rows, and their Y, stay monotone.
// Binary search the rows intersecting a viewport (or a hit-test point).
template<class CellRect>
Range IntersectingRows(int count, int columns, float left, float top, float right, float bottom, CellRect rect) {
    if (count <= 0 || columns <= 0) return {0, 0};
    const int rows = 1 + (count - 1) / columns;
    auto firstRow = [&](auto skip) {
        int lo = 0, hi = rows;
        while (lo < hi) {
            const int row = lo + (hi - lo) / 2;
            const int index = row * columns;
            if (skip(index)) lo = row + 1;
            else hi = row;
        }
        return lo < rows ? lo * columns : count;
    };
    const int begin = firstRow([&](int first) {
        const auto cell = rect(first + std::min(columns, count - first) - 1);
        // A partial last row can have a shorter right edge. Let the exact
        // per-cell clip handle it so the search predicate stays monotone.
        return cell.bottom < top || (count - first >= columns && cell.right < left);
    });
    const int end = firstRow([&](int first) {
        const auto cell = rect(first);
        return cell.top <= bottom && cell.left <= right;
    });
    return {begin, std::max(begin, end)};
}

struct Request {
    size_t id;
    std::wstring path;
    float distance;
    int pixels;
    bool slow;
    bool archive;
    size_t archiveIndex;
    int settledPixels = 0;
};

// Owned by ThumbnailManager under its queue lock. Only queued work is
// discarded on scroll. An active request can become visible again.
class Schedule {
    struct Entry {
        Request request;
        bool visible = true;
        bool active = false;
        bool preview = false;
    };
    std::unordered_map<size_t, Entry> entries;

  public:
    void Begin() {
        for (auto &pair : entries)
            pair.second.visible = false;
    }
    void Want(Request request) {
        const auto id = request.id;
        auto it = entries.find(id);
        if (it == entries.end()) {
            entries.emplace(id, Entry{std::move(request)});
        } else {
            auto &e = it->second;
            e.visible = true;
            e.request.distance = request.distance;
            e.request.pixels = request.pixels;
            e.request.settledPixels = request.settledPixels;
        }
    }
    void Preview(Request request) {
        for (auto &pair : entries)
            pair.second.preview = false;
        End();
        auto [it, inserted] = entries.try_emplace(request.id, Entry{request, false, false, true});
        auto &e = it->second;
        e.preview = true;
        e.request.pixels = std::max(e.request.pixels, request.pixels);
    }
    void End() {
        std::erase_if(entries, [](const auto &pair) {
            return !pair.second.visible && !pair.second.active && !pair.second.preview;
        });
    }
    bool Take(bool slow, Request &out) {
        Entry *best = nullptr;
        for (auto &pair : entries) {
            auto &e = pair.second;
            const auto &r = e.request;
            if (e.active || (!e.visible && !e.preview) || r.slow != slow)
                continue;
            // A gallery has one active archive. Preserve solid archive order.
            if (!best || (e.preview != best->preview ? e.preview :
                (r.archive && best->request.archive ? r.archiveIndex < best->request.archiveIndex
                                                    : r.distance < best->request.distance)))
                best = &e;
        }
        if (!best)
            return false;
        best->active = true;
        out = best->request;
        // Avoid extracting an archive entry or decoding a heavy image twice.
        if (slow)
            out.pixels = std::max(out.pixels, out.settledPixels);
        return true;
    }
    bool Finish(size_t id, bool retrySlow) {
        auto it = entries.find(id);
        if (it == entries.end())
            return false;
        auto &e = it->second;
        if (retrySlow && (e.visible || e.preview)) {
            e.active = false;
            e.request.slow = true;
            return true;
        }
        entries.erase(it);
        return false;
    }
    void Clear() { entries.clear(); }
};
} // namespace QuickView::Gallery
