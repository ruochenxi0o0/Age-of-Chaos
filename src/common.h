// 乱纪·七响 — shared constants, math and color helpers (no platform dependencies)
#pragma once
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <algorithm>
#include <random>

static constexpr int W = 1024;
static constexpr int H = 640;
static constexpr float PI = 3.14159265358979f;
static constexpr float TAU = 6.28318530717959f;

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s) { x *= s; y *= s; return *this; }
};

inline float vlen(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float vlen2(Vec2 v) { return v.x * v.x + v.y * v.y; }
inline float vdot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline Vec2 vnorm(Vec2 v) { float l = vlen(v); return l > 1e-6f ? v / l : Vec2(1, 0); }
inline Vec2 vperp(Vec2 v) { return {-v.y, v.x}; }
inline Vec2 vfromAngle(float a) { return {std::cos(a), std::sin(a)}; }
inline float vangle(Vec2 v) { return std::atan2(v.y, v.x); }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float dist2(Vec2 a, Vec2 b) { float dx = a.x - b.x, dy = a.y - b.y; return dx * dx + dy * dy; }
inline float smoothf(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
inline uint32_t colMix(uint32_t a, uint32_t b, float t) {
    t = clampf(t, 0, 1);
    auto ch = [&](int sh) { return (int)lerpf((float)((a >> sh) & 255), (float)((b >> sh) & 255), t); };
    return 0xFF000000u | ((uint32_t)ch(16) << 16) | ((uint32_t)ch(8) << 8) | (uint32_t)ch(0);
}
// Deterministic integer hash for visual noise / glitch bands.
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
inline float hash01(uint32_t x) { return (float)(hash32(x) & 0xFFFFFF) / 16777216.0f; }
