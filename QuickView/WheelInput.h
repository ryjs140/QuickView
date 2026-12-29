#pragma once
#include "EditState.h"

namespace MouseModMask {

// WM_MOUSEWHEEL and WM_MOUSEHWHEEL carry a snapshot of the gesture. Use the
// same snapshot for the file rail, GIF counter, minimap and canvas. Alt is the
// only supported modifier that isn't carried by the message.
constexpr uint8_t FromWheel(WPARAM wParam, bool alt, bool swapXButtons) noexcept {
    const WORD keys = GET_KEYSTATE_WPARAM(wParam);
    uint8_t result = alt ? Alt : None;
    if (keys & MK_CONTROL) result |= Ctrl;
    if (keys & MK_SHIFT)   result |= Shift;
    if (keys & MK_LBUTTON) result |= HoldLeft;
    if (keys & MK_RBUTTON) result |= HoldRight;
    if (keys & MK_MBUTTON) result |= HoldMiddle;
    if (keys & MK_XBUTTON1) result |= swapXButtons ? HoldX2 : HoldX1;
    if (keys & MK_XBUTTON2) result |= swapXButtons ? HoldX1 : HoldX2;
    return result;
}

} // namespace MouseModMask
