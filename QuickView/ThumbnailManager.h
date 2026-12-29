#pragma once
#include "pch.h"
#include "ImageLoader.h"
#include <unordered_map>
#include <list>
#include <mutex>
#include <thread>
#include <condition_variable>
#include "ThumbnailSchedule.h"
#include <atomic>

#define WM_THUMB_KEY_READY (WM_USER + 101)

class ThumbnailManager {
public:
    ThumbnailManager();
    ~ThumbnailManager();

    // Singleton-like access if needed, or passed as dependency. 
    // For now, let's assume it's a member of MainWindow.

    // Debug Stats (Removed)


    struct ImageInfo {
        int origWidth;
        int origHeight;
        uint64_t fileSize;
        bool isValid;
        bool isFailed;
    };
    ImageInfo GetImageInfo(size_t imageId);

    void Initialize(HWND hwnd, CImageLoader* pLoader);
    void Shutdown();

    ComPtr<ID2D1Bitmap> GetThumbnail(size_t imageId, ID2D1RenderTarget* pRT,
                                      int target, bool& needsRequest);
    void SubmitVisible(std::vector<QuickView::Gallery::Request>& requests);
    static constexpr int PreviewPixels = 192;
    void SubmitPreview(size_t id, const std::wstring& path);

    // Inject pre-rasterized thumb (e.g. live WebView CapturePreview → gallery share).
    void InjectThumbnail(size_t imageId, CImageLoader::ThumbData data);

    // Call this when file list changes completely
    void ClearCache();
    // Evict a single entry from both L1 and L2 caches upon file deletion
    void Evict(size_t imageId);

    void ClearQueue();

private:
    HWND m_hwnd = nullptr;
    CImageLoader* m_pLoader = nullptr;

    // --- Cache Storage ---
    // Combined L1+L2 entry for simplicity, but strictly managed thread access
    // L1 part accessed by Worker (Write) and UI (Read/Consume)
    // L2 part accessed by UI only
    // Wait, separate maps might be cleaner for locking? 
    // Or just one map protected by mutex?
    // User requested L1/L2 distinction.
    // L1: Raw DataMap. L2: BitmapMap.
    // Index -> RawData
    // Index -> Bitmap
    // Actually, locking individual entries is complex.
    // Let's use a single mutex for the cache structure.
    
    std::mutex m_cacheMutex;
    std::unordered_map<size_t, CImageLoader::ThumbData> m_l1Cache; // Worker writes, UI reads
    std::unordered_map<size_t, ComPtr<ID2D1Bitmap>> m_l2Cache;     // UI only (but we track size here)
    
    // LRU Tracking
    std::list<size_t> m_lruList; 
    std::unordered_map<size_t, std::list<size_t>::iterator> m_lruMap;
    size_t m_currentCacheSize = 0;
    
    // Constants moved below for organizational clarity

    std::vector<std::thread> m_workers;
    std::mutex m_queueMutex;
    std::condition_variable m_ready;
    QuickView::Gallery::Schedule m_schedule;
    bool m_running = false;
    uint64_t m_generation = 0;

    void WorkerLoop(bool slow);
    void StoreLocked(size_t imageId, CImageLoader::ThumbData data);
    void EvictLRU();
    void AddToLRU(size_t imageId, size_t size);
    void TouchLRU(size_t imageId);

    const size_t MAX_CACHE_SIZE = 512 * 1024 * 1024; // [v6.0.6] Increased to 512MB for 4K/8K assets
    const size_t MAX_CACHE_COUNT = 2000;
};
