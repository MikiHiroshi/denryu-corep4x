#pragma once
// 共通の型と小さな数学関数
#include <cmath>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace dr {
namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

constexpr float PI = 3.14159265f;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
// a から b にかけて 0 から 1 へなめらかに変わる
inline float smooth(float a, float b, float x) {
  const float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline float bump(float x) { return std::exp(-x * x); }
inline uint16_t swap16(uint32_t v) { return (uint16_t)(v >> 8 | v << 8); }
inline uint32_t to8(float v) { return (uint32_t)(clampf(v, 0.0f, 1.0f) * 255.0f); }
inline g2::Color rgb(float r, float g, float b) { return g2::makeColor(to8(r), to8(g), to8(b)); }
inline uint16_t pack565(float r, float g, float b, float dither = 0.5f) {
  const auto q = [dither](float v, float m) { return (uint32_t)clampf(v * m + dither, 0.0f, m); };
  return (uint16_t)(q(r, 31.0f) << 11 | q(g, 63.0f) << 5 | q(b, 31.0f));
}
// 4 x 4 の組織的ディザ。0..1
inline float bayer(int x, int y) {
  static const uint8_t M[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  return ((float)M[(y & 3) << 2 | (x & 3)] + 0.5f) / 16.0f;
}

// 再現できる乱数
struct Random {
  uint32_t s;
  uint32_t next() {
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return s;
  }
  float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
  float range(float a, float b) { return a + (b - a) * unit(); }
};
}  // namespace dr
