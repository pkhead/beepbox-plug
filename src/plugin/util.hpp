#pragma once

#include <functional>

namespace bbxplug::util {
struct defer {
    std::function<void()> f;
    defer(std::function<void()> f) : f(f) {}
    ~defer() { f(); }
};
} // namespace bbxplug::util