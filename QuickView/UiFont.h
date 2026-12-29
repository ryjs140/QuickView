#pragma once

#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string>

namespace UiFont {
    // Set once at startup so cached text formats stay consistent across panels.
    inline std::wstring activeFamily;

    inline bool Available(const std::wstring& family) {
        if (family.empty() || family.size() >= LF_FACESIZE || family.front() == L'@') return false;

        Microsoft::WRL::ComPtr<IDWriteFactory> factory;
        Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) ||
            FAILED(factory->GetSystemFontCollection(&fonts))) return false;

        UINT32 index = 0;
        BOOL found = FALSE;
        return SUCCEEDED(fonts->FindFamilyName(family.c_str(), &index, &found)) && found;
    }

    inline void Initialize(const std::wstring& family) {
        activeFamily = Available(family) ? family : L"";
    }

    inline const wchar_t* Family(const wchar_t* fallback = L"Segoe UI") {
        return activeFamily.empty() ? fallback : activeFamily.c_str();
    }
}
