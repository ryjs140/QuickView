#include "pch.h"
#include "gtest/gtest.h"
#include "UiFont.h"

TEST(UiFont, ResetPreservesPerSurfaceDefaults) {
    UiFont::Initialize(L"Arial");
    EXPECT_STREQ(UiFont::Family(L"System default"), L"Arial");
    UiFont::Initialize(L"");
    EXPECT_STREQ(UiFont::Family(), L"Segoe UI");
    EXPECT_STREQ(UiFont::Family(L"System default"), L"System default");
}

TEST(UiFont, InvalidFamiliesFallBack) {
    EXPECT_FALSE(UiFont::Available(L"@Arial"));
    EXPECT_FALSE(UiFont::Available(std::wstring(LF_FACESIZE, L'x')));
    UiFont::Initialize(L"QuickView Missing Font F001");
    EXPECT_STREQ(UiFont::Family(L"System default"), L"System default");
}
