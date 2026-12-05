#pragma once

#include <cmath>
#include <functional>
#include <imgui/imgui.h>

namespace bbxplug::util {

// b must be a positive number
inline float fwrapf(float a, float b) {
    float mod = fmodf(a, b);
    if (mod < 0.0) return b + mod;
    return mod;
}

template <typename T> inline T clamp(T v, T min = 0, T max = 1) {
    if (v < min) return min;
    if (v > max) return max;
    return v;
}

template <typename T> inline T min(T a, T b) { return (a < b) ? a : b; }
template <typename T> inline T max(T a, T b) { return (a > b) ? a : b; }

struct hsv {
  public:
    float h;
    float s;
    float v;

    inline constexpr hsv() : h(0.f), s(0.f), v(0.f) {}
    inline constexpr hsv(float h, float s, float v) : h(h), s(s), v(v) {}
};

struct color {
  public:
    float r;
    float g;
    float b;

    inline constexpr color() : r(0.f), g(0.f), b(0.f) {}
    inline constexpr color(float r, float g = 0.f, float b = 0.f) noexcept
        : r(r), g(g), b(b) {}

    hsv to_hsv() const;
    static color from_hsv(const hsv &hsv);

    inline constexpr ImVec4 to_imvec4(float a) { return ImVec4(r, g, b, a); }

    inline constexpr operator ImVec4() { return ImVec4(r, g, b, 1.0f); }
};

struct defer {
    std::function<void()> f;
    defer(std::function<void()> f) : f(f) {}
    ~defer() { f(); }
};
} // namespace bbxplug::util