// engine/core/types.h — fundamental value types used across the engine.
// Internal header; not part of the public ABI (the C ABI has its own PODs).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace prism {

struct Vec2 {
    float x = 0.0f, y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}

    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(float s) const { return {x / s, y / s}; }
    Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr bool operator==(const Vec2&) const = default;
    float length() const { return std::sqrt(x * x + y * y); }
};
inline constexpr Vec2 operator*(float s, Vec2 v) { return v * s; }

struct Rect {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(float x_, float y_, float w_, float h_) : x(x_), y(y_), width(w_), height(h_) {}
    static constexpr Rect from_min_max(Vec2 mn, Vec2 mx) {
        return {mn.x, mn.y, mx.x - mn.x, mx.y - mn.y};
    }

    constexpr Vec2 min() const { return {x, y}; }
    constexpr Vec2 max() const { return {x + width, y + height}; }
    constexpr Vec2 center() const { return {x + width * 0.5f, y + height * 0.5f}; }
    constexpr bool contains(Vec2 p) const {
        return p.x >= x && p.y >= y && p.x < x + width && p.y < y + height;
    }
    constexpr bool overlaps(const Rect& o) const {
        return x < o.x + o.width && x + width > o.x && y < o.y + o.height && y + height > o.y;
    }
    Rect intersect(const Rect& o) const {
        const float x0 = x > o.x ? x : o.x;
        const float y0 = y > o.y ? y : o.y;
        const float x1 = (x + width) < (o.x + o.width) ? (x + width) : (o.x + o.width);
        const float y1 = (y + height) < (o.y + o.height) ? (y + height) : (o.y + o.height);
        return {x0, y0, x1 > x0 ? x1 - x0 : 0.0f, y1 > y0 ? y1 - y0 : 0.0f};
    }
    Rect expand(float amount) const {
        return {x - amount, y - amount, width + amount * 2.0f, height + amount * 2.0f};
    }
    constexpr bool empty() const { return width <= 0.0f || height <= 0.0f; }
};

// Straight-alpha RGBA, components in [0,1]. Internal rendering converts to
// packed 0xRRGGBBAA at the DrawList boundary.
struct Color {
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;

    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1.0f) : r(r_), g(g_), b(b_), a(a_) {}

    static constexpr Color rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
    }
    static constexpr Color from_u32(uint32_t rgba) {
        return rgba8(uint8_t(rgba >> 24), uint8_t(rgba >> 16), uint8_t(rgba >> 8), uint8_t(rgba));
    }
    constexpr uint32_t to_u32() const {
        const auto q = [](float v) -> uint32_t {
            return v <= 0.0f ? 0u : (v >= 1.0f ? 255u : uint32_t(v * 255.0f + 0.5f));
        };
        return (q(r) << 24) | (q(g) << 16) | (q(b) << 8) | q(a);
    }
    constexpr Color with_alpha(float alpha) const { return {r, g, b, alpha}; }
    Color premultiplied() const { return {r * a, g * a, b * a, a}; }
};

// ---------------------------------------------------------------- hash ----

// FNV-1a 32-bit. Stable across runs/platforms; used for widget identity.
inline uint32_t hash_bytes(const void* data, size_t size, uint32_t seed = 2166136261u) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint32_t h = seed;
    for (size_t i = 0; i < size; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}
inline uint32_t hash_string(const char* str, uint32_t seed = 2166136261u) {
    uint32_t h = seed;
    for (const char* p = str; *p; ++p) {
        h ^= uint8_t(*p);
        h *= 16777619u;
    }
    return h;
}

// ------------------------------------------------------------- scalars ----

template <typename T>
constexpr T clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float saturate(float v) { return clamp(v, 0.0f, 1.0f); }

} // namespace prism
