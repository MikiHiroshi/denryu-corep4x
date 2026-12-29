#include "shaders.hpp"

#include <cstring>

namespace dr {
namespace {
constexpr uint32_t SPREAD = 0x07E0F81Fu;  // RGB565 の 3 色を離して置く形
inline uint32_t spread(uint32_t c) { return (c | c << 16) & SPREAD; }
inline uint16_t gather(uint32_t s) { return (uint16_t)(s | s >> 16); }
// 3 色をまとめて足し、あふれた色は最大にとどめる
inline uint32_t addSaturated(uint32_t a, uint32_t b) {
  const uint32_t sum = a + b, over = sum & 0x08010020u;  // 各色の桁あふれ (G, R, B)
  if (!over) return sum;
  return (sum & SPREAD) | (over & 0x08000000u ? 0x07E00000u : 0) | (over & 0x00010000u ? 0xF800u : 0) | (over & 0x20u ? 0x1Fu : 0);
}
constexpr int MAX_W = 480;
uint16_t copyRow[2][MAX_W];  // 描画コアごとの作業行
}  // namespace

// ---------------------------------------------------------------------------
// 装甲。法線は赤と緑、発光の強さは青に入れてスパンシェーダーへ渡す
// (頂点の色の赤が発光の強さ)
void armorVertex(const g3::VertexShaderContext &ctx, const g3::VertexIn &in, uint16_t,
                 g3::VertexOut &out) {
  const g3::vec3s n = ctx.viewNormal(in.normal);
  out.color = {n.x * 0.5f + 0.5f, 0.5f - n.y * 0.5f, (float)g2::colorR(in.color) * (1.0f / 255.0f)};
}

void armorSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const ArmorUniforms &u = *(const ArmorUniforms *)a.user;
  uint16_t *d = (uint16_t *)a.row + a.x;
  int32_t nx = a.r, ny = a.g, gl = a.b;
  uint32_t tu = (uint32_t)a.u, tv = (uint32_t)a.v;
  const uint32_t *const relief = u.relief;
  const uint16_t *const matcap = u.matcap;
  const uint32_t *const glow = u.glow;
  for (int i = a.n; i > 0; i--) {
    const uint32_t t = relief[(tv >> 16 & (RELIEF - 1)) * RELIEF + (tu >> 16 & (RELIEF - 1))];
    int x = (nx >> 16) + (int8_t)t, y = (ny >> 16) + (int8_t)(t >> 8);
    x = x < 0 ? 0 : (x > 255 ? 255 : x);
    y = y < 0 ? 0 : (y > 255 ? 255 : y);
    uint32_t c = spread(matcap[(y >> 1) * MATCAP + (x >> 1)]);
    c = ((c * (t >> 27)) >> 5) & SPREAD;
    // 溝からもれる光を、あふれないように足す
    const uint32_t light = ((uint32_t)(gl >> 16) * (t >> 16 & 255)) >> 10;
    if (light) {
      c = addSaturated(c, glow[light & 63]);
    }
    *d++ = swap16(gather(c));
    nx += a.dr, ny += a.dg, gl += a.db;
    tu += (uint32_t)a.du, tv += (uint32_t)a.dv;
  }
}

// ---------------------------------------------------------------------------
void skySpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const uint16_t *const texels = (const uint16_t *)a.texture->pixels;
  uint16_t *d = (uint16_t *)a.row + a.x;
  const int sh = 16 - a.log2w;
  const uint32_t mu = (1u << a.log2w) - 1, mv = ((1u << a.log2h) - 1) << a.log2w;
  uint32_t u = (uint32_t)a.u, v = (uint32_t)a.v;
  const uint32_t du = (uint32_t)a.du, dv = (uint32_t)a.dv;
  const auto next = [&] {
    const uint16_t c = texels[(v >> sh & mv) | (u >> 16 & mu)];
    u += du, v += dv;
    return c;
  };
  int n = a.n;
  const int k0 = a.r >> 16, k1 = (a.r + a.dr * (n - 1)) >> 16;
  if (k0 <= SKY_BASE + 1 && k1 <= SKY_BASE + 1) {
    for (; n >= 4; n -= 4, d += 4) d[0] = next(), d[1] = next(), d[2] = next(), d[3] = next();
    while (n-- > 0) *d++ = next();
    return;
  }
  int32_t k = a.r / SKY_BASE;  // 16 ビット小数の倍率
  const int32_t dk = a.dr / SKY_BASE;
  for (; n > 0; n--, k += dk) {
    const uint32_t c = swap16(next()), f = (uint32_t)(k >> 11);  // 32 で等倍
    uint32_t r = (c >> 11) * f >> 5, g = (c >> 5 & 63) * f >> 5, b = (c & 31) * f >> 5;
    r = r > 31 ? 31 : r, g = g > 63 ? 63 : g, b = b > 31 ? 31 : b;
    *d++ = swap16(r << 11 | g << 5 | b);
  }
}

// ---------------------------------------------------------------------------
// 海。先に描かれた逆さの景色を読み、波でずらして暗く重ねる。
// カメラは横に傾かないので、1 行の中では距離が一定になる
void seaSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const SeaUniforms &u = *(const SeaUniforms *)a.user;
  if (a.n <= 0 || a.n > MAX_W) return;
  uint16_t *const dst = (uint16_t *)a.row + a.x;
  uint16_t *const src = copyRow[a.ctx & 1];
  std::memcpy(src, dst, (size_t)a.n * 2);

  const float sy = (u.cy - ((float)a.screenY + 0.5f)) / u.focal;
  const float down = clampf(-(u.fwd.y + u.up.y * sy), 0.0008f, 2.0f);
  const float k = u.eye.y / down;  // 視線方向の距離
  const float sx = ((float)a.screenX + 0.5f - u.cx) / u.focal;
  const float px = u.eye.x + k * (u.fwd.x + u.up.x * sy + u.right.x * sx);
  const float pz = u.eye.z + k * (u.fwd.z + u.up.z * sy + u.right.z * sx);
  const float dx = k * u.right.x / u.focal, dz = k * u.right.z / u.focal;

  // 2 方向に流れる波を重ねる(8.24 で表の一周が 2^32)
  const auto phase = [](float v) {
    v -= std::floor(v);
    return (uint32_t)(v * 4294967040.0f);
  };
  const auto step = [](float v) { return (uint32_t)(int32_t)clampf(v * 4294967296.0f, -2.1e9f, 2.1e9f); };
  constexpr float S1 = 1.0f / 9.0f, S2 = 1.0f / 3.7f;
  uint32_t u1 = phase(px * S1 + u.time * 0.045f), v1 = phase(pz * S1 + u.time * 0.06f);
  uint32_t u2 = phase(pz * S2 - u.time * 0.10f), v2 = phase(px * S2 + u.time * 0.07f);
  const uint32_t du1 = step(dx * S1 * 2), dv1 = step(dz * S1 * 2), du2 = step(dz * S2 * 2), dv2 = step(dx * S2 * 2);
  constexpr int SH = 32 - 7;

  // 遠くほど波は細かく、ずれは小さい
  const float calm = clampf(9.0f / (k + 2.0f), 0.05f, 1.0f);
  const int bend = (int)(calm * 190.0f);
  const float grazing = 1.0f - clampf(down * 1.3f, 0.0f, 1.0f);
  const int keep = (int)(9.0f + 15.0f * grazing);  // 映り込みの残し方 /32
  const int glint = (int)(calm * 150.0f);

  // 月の光の道と稲光の、画素ごとの強さ (16 画素ごとに計算)
  const float width = 26.0f + 90.0f * (1.0f - grazing);
  constexpr int CELL = 16;
  float m0 = 0, r0 = 0;
  const auto lights = [&](int i, float &moon, float &ring) {
    const float x = (float)(a.screenX + i);
    const float mx = (x - u.moonX) / width, fx = (x - u.flashX) / 150.0f;
    moon = u.moonPower / (1.0f + mx * mx);
    const float wx = px + dx * (float)i, wz = pz + dz * (float)i;
    ring = u.flash * 0.7f / (1.0f + fx * fx);
    for (const Ripple &p : u.ripples) {
      if (p.power <= 0) continue;
      const float ex = wx - p.x, ez = wz - p.z;
      const float r = std::sqrt(ex * ex + ez * ez), e = (r - p.radius) * 1.1f;
      ring += p.power / (1.0f + e * e * 4.0f);
      if (r < p.radius) ring += p.power * 0.18f;
    }
    ring = clampf(ring, 0.0f, 2.5f);
  };
  lights(0, m0, r0);

  const int last = a.n - 1;
  for (int i = 0; i < a.n;) {
    float m1, r1;
    lights(i + CELL, m1, r1);
    int32_t moon = (int32_t)(m0 * 65536.0f), ring = (int32_t)(r0 * 65536.0f);
    const int32_t dm = (int32_t)((m1 - m0) * (65536.0f / (CELL / 2)));
    const int32_t dr = (int32_t)((r1 - r0) * (65536.0f / (CELL / 2)));
    m0 = m1, r0 = r1;
    const int e = i + CELL < a.n ? i + CELL : a.n;
    for (; i < e; i += 2) {
      const int8_t *const w1 = u.waves + (((v1 >> SH) * WAVE + (u1 >> SH)) << 1);
      const int8_t *const w2 = u.waves + (((v2 >> SH) * WAVE + (u2 >> SH)) << 1);
      u1 += du1, v1 += dv1, u2 += du2, v2 += dv2;
      const int slopeX = w1[0] + w2[1], slopeZ = w1[1] + w2[0];
      const int shift = (slopeX * bend) >> 10;
      // 手前へ傾いた面ほど光をかえす
      int g = ((slopeZ + 30) * glint) >> 8;
      g = g < 2 ? 2 : g;
      int red = (moon * g) >> 17, cyan = (ring * (g + 10)) >> 17;
      moon += dm, ring += dr;
      red = red > 31 ? 31 : red, cyan = cyan > 40 ? 40 : cyan;
      int lr = red + (cyan >> 2), lg = (red >> 1) + (cyan * 5 >> 2), lb = (red >> 3) + cyan + 1;
      lr = lr > 31 ? 31 : lr, lg = lg > 63 ? 63 : lg, lb = lb > 31 ? 31 : lb;
      const uint32_t light = (uint32_t)lg << 21 | (uint32_t)lr << 11 | (uint32_t)lb;
      const int kk = keep + (slopeZ >> 3);
      const uint32_t f = (uint32_t)(kk < 6 ? 6 : (kk > 30 ? 30 : kk));
      const int n = i + 1 < a.n ? 2 : 1;
      for (int j = 0; j < n; j++) {
        int at = i + j + shift;
        if ((unsigned)at > (unsigned)last) at = at < 0 ? 0 : last;
        const uint32_t c = (spread(swap16(src[at])) * f >> 5) & SPREAD;
        dst[i + j] = swap16(gather(addSaturated(c, light)));
      }
    }
  }
}

// ---------------------------------------------------------------------------
// 表

void makeMatcap(uint16_t *out, bool gold) {
  for (int j = 0; j < MATCAP; j++) {
    for (int i = 0; i < MATCAP; i++) {
      float x = ((float)i + 0.5f) / (MATCAP / 2) - 1.0f, y = 1.0f - ((float)j + 0.5f) / (MATCAP / 2);
      const float r2 = x * x + y * y;
      if (r2 > 0.98f) {
        const float s = std::sqrt(0.98f / r2);
        x *= s, y *= s;
      }
      const float z = std::sqrt(clampf(1.0f - x * x - y * y, 0.0f, 1.0f));
      // 反射の向き。夜空、赤い水平線、暗い海を映す
      const float ry = 2.0f * z * y, rx = 2.0f * z * x;
      const auto spot = [&](float lx, float ly, float lz, float power) {
        const float l = std::sqrt(lx * lx + ly * ly + lz * lz);
        const float d = (x * lx + y * ly + z * lz) / l;
        return d > 0 ? std::pow(d, power) : 0.0f;
      };
      const float rim = std::pow(1.0f - z, 2.6f);
      const float sky = smooth(0.05f, 0.9f, ry), line = bump((ry - 0.08f) * 5.0f);
      const float key = spot(-0.45f, 0.75f, 0.55f, 42.0f), broad = spot(-0.35f, 0.7f, 0.6f, 5.0f);
      const float side = spot(0.9f, 0.15f, 0.35f, 9.0f);
      const float streak = 0.5f + 0.5f * std::sin(rx * 7.0f + ry * 4.0f);
      float r, g, b;
      if (gold) {
        r = 0.10f + 0.55f * broad + 0.40f * sky + 0.55f * line + 1.0f * key + 0.75f * side + 0.8f * rim;
        g = 0.045f + 0.36f * broad + 0.24f * sky + 0.20f * line + 0.95f * key + 0.28f * side + 0.34f * rim;
        b = 0.02f + 0.08f * broad + 0.06f * sky + 0.03f * line + 0.70f * key + 0.05f * side + 0.08f * rim;
      } else {
        r = 0.012f + 0.07f * broad + 0.06f * sky + 0.50f * line * streak + 0.95f * key + 0.85f * side + 0.45f * rim * (x > 0 ? 1.0f : 0.25f);
        g = 0.016f + 0.11f * broad + 0.15f * sky + 0.08f * line * streak + 1.0f * key + 0.13f * side + 0.45f * rim * (x > 0 ? 0.2f : 0.9f);
        b = 0.030f + 0.20f * broad + 0.30f * sky + 0.08f * line * streak + 1.0f * key + 0.12f * side + 0.75f * rim * (x > 0 ? 0.3f : 1.0f);
      }
      out[j * MATCAP + i] = pack565(r, g, b, bayer(i, j));
    }
  }
}

// 半分ずつずれて重なる鱗。縁が光る溝になる
void makeScaleRelief(uint32_t *out) {
  constexpr float P = 16.0f;  // 鱗の大きさ(テクセル)
  const auto height = [](float x, float y, float &edge) {
    // 頭側の鱗が尾側に覆いかぶさるので、頭側から順に調べる
    const float row = std::floor(y / P);
    for (int k = -1; k <= 1; k++) {
      const float rowK = row + (float)k;
      const float ox = ((int)(rowK + 1024.0f) & 1) ? P * 0.5f : 0.0f;
      float dx = x - ox;
      dx -= std::floor(dx / P + 0.5f) * P;
      const float dy = y - (rowK * P - P * 0.15f);
      // 先のとがった形
      const float w = std::fabs(dx) / (P * 0.56f), l = dy / (P * 1.5f);
      const float s = w * w * 0.9f + l * l * (0.55f + 0.45f * w);
      if (dy >= -P * 0.1f && s < 1.0f) {
        edge = 1.0f - s;
        const float keel = clampf(1.0f - std::fabs(dx) / 2.2f, 0.0f, 1.0f);  // 中央の稜線
        return (1.0f - s) * 0.4f + l * 0.95f + keel * 0.22f;
      }
    }
    edge = 0;
    return 0.0f;
  };
  for (int j = 0; j < RELIEF; j++) {
    for (int i = 0; i < RELIEF; i++) {
      float e, e1;
      const float x = (float)i, y = (float)j;
      const float h = height(x, y, e);
      const float hx = height(x + 1, y, e1) - height(x - 1, y, e1), hy = height(x, y + 1, e1) - height(x, y - 1, e1);
      const int dx = (int)clampf(-hx * 110.0f, -80.0f, 80.0f), dy = (int)clampf(hy * 90.0f, -80.0f, 80.0f);
      const float seam = std::pow(clampf(1.0f - e * 2.1f, 0.0f, 1.0f), 1.3f);
      const float shade = clampf(0.45f + h * 0.55f, 0.25f, 1.0f);
      out[j * RELIEF + i] = (uint32_t)(uint8_t)dx | (uint32_t)(uint8_t)dy << 8 | to8(seam) << 16 | to8(shade) << 24;
    }
  }
}

// 頭や刃に使う、細い継ぎ目のある板
void makePanelRelief(uint32_t *out) {
  Random rnd = {977};
  for (int j = 0; j < RELIEF; j++) {
    const int grain = (int)rnd.range(-1.5f, 1.5f);  // 研磨の筋
    for (int i = 0; i < RELIEF; i++) {
      const bool groove = (j & 31) == 0 || ((i + (j >> 5) * 13) & 31) == 0;
      const int px = (i + (j >> 5) * 13) & 31, py = j & 31;
      const int dy = groove ? 34 : (py - 16) * 2 + grain, dx = groove ? 0 : (16 - px) * 2;
      out[j * RELIEF + i] = (uint32_t)(uint8_t)dx | (uint32_t)(uint8_t)dy << 8 |
                            (groove ? 255u : 120u) << 16 | (groove ? 130u : 235u) << 24;
    }
  }
}

void makeGlow(uint32_t *out, bool gold) {
  for (int i = 0; i < 64; i++) {
    const float t = (float)i / 63.0f, hot = smooth(0.55f, 1.0f, t);
    const float r = gold ? t * 1.5f : hot * 0.85f;
    const float g = gold ? t * t * 0.75f + hot * 0.25f : t * 0.95f;
    const float b = gold ? hot * 0.6f : t * 1.35f;
    out[i] = spread(pack565(r, g, b));
  }
}

void makeWaves(int8_t *out) {
  Random rnd = {4242};
  struct W { int kx, kz; float amp, phase; } w[14];
  for (int i = 0; i < 14; i++) {
    const int m = 1 + i / 2;
    w[i] = {(int)rnd.range(-(float)m - 0.99f, (float)m + 0.99f), (int)rnd.range(1.0f, (float)m + 1.99f), 0,
            rnd.range(0, 2 * PI)};
    w[i].amp = 20.0f / std::sqrt((float)m + 0.5f);
  }
  for (int j = 0; j < WAVE; j++) {
    for (int i = 0; i < WAVE; i++) {
      float sx = 0, sz = 0;
      for (const W &q : w) {
        const float c = std::cos(2 * PI * (float)(q.kx * i + q.kz * j) / WAVE + q.phase) * q.amp;
        const float l = std::sqrt((float)(q.kx * q.kx + q.kz * q.kz));
        sx += c * (float)q.kx / l, sz += c * (float)q.kz / l;
      }
      out[(j * WAVE + i) * 2] = (int8_t)clampf(sx, -63, 63);
      out[(j * WAVE + i) * 2 + 1] = (int8_t)clampf(sz, -63, 63);
    }
  }
}
}  // namespace dr
