#pragma once
#include <algorithm>
#include <cmath>

namespace PhotoSeek {
inline int IndexAt(float x, float left, float right, int count) {
    if (count < 2 || right <= left) return -1;
    const double fraction = std::clamp((double(x) - left) / (right - left), 0.0, 1.0);
    return static_cast<int>(std::lround(fraction * (count - 1)));
}
inline float Position(int index, float left, float right, int count) {
    if (count < 2 || right <= left) return left;
    return static_cast<float>(left + (right - left) * (std::clamp(index, 0, count - 1) / double(count - 1)));
}
}
