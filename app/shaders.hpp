#pragma once
// 独自のスパンシェーダー: 装甲(鱗の凹凸と発光)と海面
#include "common.hpp"

namespace dr {

constexpr int MATCAP = 128;  // 映り込みの表の一辺
constexpr int RELIEF = 64;   // 凹凸の表の一辺

struct ArmorUniforms {
  const uint16_t *matcap;  // 法線の向き -> 色 (RGB565)。y は上が 0
  const uint32_t *relief;  // 凹凸: dx | dy << 8 (符号つき) | 溝の光 << 16 | 明るさ << 24
  const uint32_t *glow;    // 発光の色。強さ 0..63 -> 0x07E0F81F に広げた RGB565
};
void armorVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t index,
                 g3::VertexOut &out);
void armorSpan(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);

constexpr int WAVE = 128;  // 波の表の一辺
struct Ripple {
  float x, z, radius, power;  // 海面に広がる光の輪
};
constexpr int RIPPLES = 4;
struct SeaUniforms {
  vec3f eye, fwd, right, up;
  float focal, cx, cy;
  float time;
  const int8_t *waves;  // WAVE x WAVE x 2 (横と奥行きの傾き)
  float moonX;          // 月の横位置(画素)
  float moonPower;
  float flash;          // 稲光
  float flashX;
  Ripple ripples[RIPPLES];
};
void seaSpan(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);

// 空: 絵をそのまま写す。稲光の間だけ明るさを掛ける(頂点色の赤、SKY_BASE で等倍)
constexpr int SKY_BASE = 160;
void skySpan(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);

// 表を作る
void makeMatcap(uint16_t *out, bool gold);
void makeScaleRelief(uint32_t *out);
void makePanelRelief(uint32_t *out);
void makeGlow(uint32_t *out, bool gold);  // 64 個
void makeWaves(int8_t *out);
}  // namespace dr
