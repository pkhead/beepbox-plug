#pragma once

#include <functional>
#include <imgui/imgui.h>

namespace bbxplug::util {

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