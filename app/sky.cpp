#include "sky.hpp"

#include "app.hpp"
#include "shaders.hpp"

namespace dr {
namespace {
uint16_t *take16(int n) { return (uint16_t *)platform::alloc((size_t)n * 2, platform::Memory::LARGE); }

inline uint32_t hash(uint32_t x, uint32_t y, uint32_t s) {
  uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
// 横方向に px 個で一周する値ノイズ。0..1
float noise(float x, float y, int px, uint32_t s) {
  const float fx = std::floor(x), fy = std::floor(y);
  float tx = x - fx, ty = y - fy;
  int ix = (int)fx % px;
  if (ix < 0) ix += px;
  const uint32_t x0 = (uint32_t)ix, x1 = (uint32_t)((ix + 1) % px), y0 = (uint32_t)((int)fy + 1000), y1 = y0 + 1;
  tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
  const auto v = [&](uint32_t a, uint32_t b) { return (float)(hash(a, b, s) >> 8) * (1.0f / 16777216.0f); };
  return mix(mix(v(x0, y0), v(x1, y0), tx), mix(v(x0, y1), v(x1, y1), tx), ty);
}
float fbm(float x, float y, int px, int octaves, uint32_t s) {
  float sum = 0, amp = 0.5f;
  for (int i = 0; i < octaves; i++) {
    sum += amp * noise(x, y, px, s + (uint32_t)i);
    x *= 2, y *= 2, px *= 2, amp *= 0.5f;
  }
  return sum;
}
struct Rgb { float r, g, b; };

// 方角 az (-Z が 0) と仰角 el の空の色
Rgb skyColor(float az, float el, int octaves) {
  const float x = (az / (2 * PI) + 0.5f) * 12.0f, y = el * 5.2f / (0.35f + el * 0.5f);
  // ノイズで座標をゆがめて、渦を巻く雲にする
  const float wx = fbm(x, y, 12, 3, 11) - 0.45f, wy = fbm(x, y + 7.3f, 12, 3, 29) - 0.45f;
  const float d = fbm(x + wx * 2.4f, y * 1.3f + wy * 2.2f, 12, octaves, 53);
  const float lit = fbm(x + wx * 2.4f + 0.10f, y * 1.3f + wy * 2.2f - 0.14f, 12, octaves > 3 ? octaves - 1 : octaves, 53);
  const float cloud = smooth(0.36f, 0.68f, d), edge = clampf((d - lit) * 5.0f + 0.25f, 0.0f, 1.0f);
  const float ex = az, ey = el - MOON_EL;
  const float dist = std::sqrt(ex * ex + ey * ey);
  const float near = std::exp(-dist * 3.6f), halo = std::exp(-dist * dist * 9.0f);
  const float low = std::exp(-el * 6.0f);
  Rgb c = {0.012f + 0.05f * low, 0.016f + 0.03f * low, 0.045f + 0.07f * low};
  c.r += cloud * (0.030f + 0.10f * edge), c.g += cloud * (0.040f + 0.13f * edge), c.b += cloud * (0.085f + 0.22f * edge);
  const float red = near * (0.16f + cloud * (0.30f + 1.5f * edge)) + halo * 0.20f;
  // 月のにじみは空に描き込む(半透明で重ねると画面全体の塗り直しになり重い)
  const float out = dist - MOON_R, ring = out > 0 ? std::exp(-out * 7.0f) : 1.0f;
  c.r += ring * 0.32f, c.g += ring * 0.065f, c.b += ring * 0.04f;
  c.r += red * 1.05f, c.g += red * 0.20f, c.b += red * 0.12f;
  return c;
}
}  // namespace

bool Sky::init() {
  uint16_t *sky = take16(W * H), *moon = take16(MW * MW), *glow = take16(GW * GW), *env = take16(EW * EH), *wisp = take16(CW * CH);
  constexpr int FW = W / 4, FH = H / 2;
  float *f = (float *)platform::alloc(sizeof(float) * 3 * FW * (FH + 1), platform::Memory::LARGE);
  if (!sky || !moon || !glow || !env || !wisp || !f) return false;

  // 雲は粗い格子で計算し、なめらかに拡大して星とディザを加える
  for (int j = 0; j <= FH; j++) {
    const float t = (float)j / FH, el = (1.0f - t) * PI / 2;
    for (int i = 0; i < FW; i++) {
      const Rgb c = skyColor(((float)i / FW - 0.5f) * 2 * PI, el, 5);
      float *p = f + (j * FW + i) * 3;
      p[0] = c.r, p[1] = c.g, p[2] = c.b;
    }
  }
  for (int j = 0; j < H; j++) {
    const float fy = (float)j * 0.5f;
    const int y0 = (int)fy;
    const float ty = fy - (float)y0;
    for (int i = 0; i < W; i++) {
      const int x0 = i >> 2, x1 = (x0 + 1) % FW;
      const float tx = (float)(i & 3) * 0.25f;
      const float *a = f + (y0 * FW + x0) * 3, *b = f + (y0 * FW + x1) * 3, *c = a + FW * 3, *d = b + FW * 3;
      float v[3];
      for (int k = 0; k < 3; k++) v[k] = mix(mix(a[k], b[k], tx), mix(c[k], d[k], tx), ty);
      const uint32_t h = hash((uint32_t)i, (uint32_t)j, 7);
      if ((h & 1023) < 3 && v[2] < 0.13f && v[0] < 0.10f) {
        const float s = 0.35f + (float)(h >> 24) / 400.0f;
        v[0] += s * 0.9f, v[1] += s * 0.95f, v[2] += s;
      }
      sky[j * W + i] = swap16(pack565(v[0] * 0.74f, v[1] * 0.74f, v[2] * 0.76f, bayer(i, j)));
    }
  }
  // 映り込み用の小さな全天図。中央が +X、右 1/4 が +Z
  for (int j = 0; j < EH; j++) {
    for (int i = 0; i < EW; i++) {
      const vec3f d = g3::envMapDir(((float)i + 0.5f) / EW, ((float)j + 0.5f) / EH);
      const float el = std::asin(clampf(d.y, -1, 1)), az = std::atan2(d.x, -d.z);
      Rgb c = skyColor(az, std::fabs(el), 3);
      const float m = std::sqrt(az * az + (el - MOON_EL) * (el - MOON_EL));
      if (m < MOON_R * 1.3f) c = {1.0f, 0.45f, 0.2f};
      const float k = el < 0 ? 0.35f : 1.6f;
      env[j * EW + i] = swap16(pack565(c.r * k, c.g * k, c.b * k + 0.05f, bayer(i, j)));
    }
  }
  // 赤い月
  for (int j = 0; j < MW; j++) {
    for (int i = 0; i < MW; i++) {
      const float x = ((float)i + 0.5f) / (MW / 2) - 1, y = ((float)j + 0.5f) / (MW / 2) - 1, r = std::sqrt(x * x + y * y);
      const float z = std::sqrt(clampf(1 - r * r, 0.0f, 1.0f)), k = 1.0f / (0.6f + z);
      const float a = fbm(x * k * 3 + 8, y * k * 3 + 8, 64, 5, 71), b = fbm(x * k * 9 + 8, y * k * 9 + 8, 256, 4, 91);
      const float sea = smooth(0.40f, 0.60f, a), rough = 0.80f + 0.45f * b;
      const float limb = 0.40f + 0.60f * std::pow(z, 0.55f), v = limb * rough * mix(0.60f, 1.12f, sea);
      moon[j * MW + i] = swap16(pack565(v * 1.08f, v * v * 0.50f, v * v * 0.24f, bayer(i, j)));
    }
  }
  for (int j = 0; j < GW; j++) {
    for (int i = 0; i < GW; i++) {
      const float x = ((float)i + 0.5f) / (GW / 2) - 1, y = ((float)j + 0.5f) / (GW / 2) - 1, r = std::sqrt(x * x + y * y);
      const float v = r < 1 ? (1 - r) * (1 - r) * (0.55f + 0.45f * bump(r * 4)) : 0;
      glow[j * GW + i] = swap16(pack565(v, v, v, v > 0 ? bayer(i, j) : 0));
    }
  }
  // 月の前を流れる薄雲
  for (int j = 0; j < CH; j++) {
    for (int i = 0; i < CW; i++) {
      const float y = (float)j / CH, d = fbm((float)i / CW * 6, y * 5, 6, 5, 131);
      float a = smooth(0.40f, 0.66f, d) * smooth(0, 0.3f, y) * smooth(1, 0.7f, y) * 0.95f;
      const float x = (float)i / CW;
      a *= smooth(0, 0.35f, x) * smooth(1, 0.65f, x);  // 四角い縁を消す
      wisp[j * CW + i] = (uint16_t)((uint32_t)clampf(a * 15 + bayer(i, j), 0, 15) << 12 | 0x212);
    }
  }
  using F = g2::PixelFormat;
  skyTex_ = {F::RGB565_SWAPPED, W, H, W * 2, sky};
  moonTex_ = {F::RGB565_SWAPPED, MW, MW, MW * 2, moon};
  glowTex_ = {F::RGB565_SWAPPED, GW, GW, GW * 2, glow};
  envTex_ = {F::RGB565_SWAPPED, EW, EH, EW * 2, env};
  wispTex_ = {F::ARGB4444, CW, CH, CW * 2, wisp};
  constexpr uint32_t FLAGS = g3::MaterialFlags::TEXTURE | g3::MaterialFlags::DOUBLE_SIDED | g3::MaterialFlags::VERTEX_COLOR;
  skyMat_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, &skyTex_, g3::BlendMode::NONE, 0, 0, 0, FLAGS};
  skyShader_ = {nullptr, skySpan, nullptr, 0};
  moonMat_ = skyMat_, moonMat_.texture = &moonTex_;
  wispMat_ = skyMat_, wispMat_.texture = &wispTex_, wispMat_.blendMode = g3::BlendMode::ALPHA;
  skyMat_.shader = &skyShader_;
  return true;
}

void Sky::put(g3::Graphics3D &g, const vec3f &eye, float viewAz, bool mirrored, const Light &l) {
  constexpr int COLS = 24, ROWS = 5;
  static const float EL[ROWS + 1] = {0.0f, 0.20f, 0.42f, 0.75f, 1.12f, 1.55f};
  const float m = mirrored ? -1.0f : 1.0f;
  const auto dir = [&](float az, float el, float r) {
    return vec3f{eye.x + r * std::sin(az) * std::cos(el), eye.y + m * r * std::sin(el), eye.z - r * std::cos(az) * std::cos(el)};
  };
  const auto wrap = [](float a) { return a - 2 * PI * std::floor(a / (2 * PI) + 0.5f); };
  g3::Vertex v[(COLS + 1) * (ROWS + 1)];
  for (int j = 0; j <= ROWS; j++) {
    for (int i = 0; i <= COLS; i++) {
      const float az = 2 * PI * (float)i / COLS - PI, away = wrap(az - l.az) * 1.7f;
      const float k = clampf(SKY_BASE / 255.0f * (1.0f + l.flash * (0.12f + 0.75f * bump(away))), 0.0f, 1.0f);
      v[j * (COLS + 1) + i] = {dir(az, EL[j], SKY_DIST), {0, 1, 0}, {(float)i / COLS, clampf(1.0f - EL[j] / (PI / 2), 0.004f, 0.996f)}, rgb(k, k, k)};
    }
  }
  uint16_t idx[COLS * ROWS * 6];
  int n = 0;
  for (int i = 0; i < COLS; i++) {
    const float mid = 2 * PI * ((float)i + 0.5f) / COLS - PI;
    if (std::fabs(wrap(mid - viewAz)) > 1.45f) continue;  // 後ろの空は描かない
    for (int j = 0; j < ROWS; j++) {
      const uint16_t a = (uint16_t)(j * (COLS + 1) + i), b = (uint16_t)(a + 1), c = (uint16_t)(a + COLS + 1), d = (uint16_t)(c + 1);
      idx[n++] = a, idx[n++] = b, idx[n++] = c, idx[n++] = b, idx[n++] = d, idx[n++] = c;
    }
  }
  const g3::VertexBuffer vb = {(uint16_t)((COLS + 1) * (ROWS + 1)), v};
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, idx, &skyMat_});

  if (std::fabs(wrap(viewAz)) > 1.4f || l.moon <= 0.01f) return;
  // 月: 円板と、にじむ光、前を横切る薄雲
  const vec3f c = dir(0, MOON_EL, SKY_DIST * 0.9f);
  const vec3f f = g3::normalize(c - eye), r = {1, 0, 0}, u = g3::cross(r, f) * -1.0f;
  const float rad = SKY_DIST * 0.9f * MOON_R;
  const auto board = [&](float hw, float hh, float ox, float oy, float u0, float u1, const g3::Material &mat, g2::Color col) {
    const vec3f o = c + r * ox + u * oy;
    const float t0 = 0.004f, t1 = 0.996f;
    g3::Vertex q[4] = {{o - r * hw + u * (hh * m), {0, 0, 1}, {u0, t0}, col}, {o + r * hw + u * (hh * m), {0, 0, 1}, {u1, t0}, col},
                       {o - r * hw - u * (hh * m), {0, 0, 1}, {u0, t1}, col}, {o + r * hw - u * (hh * m), {0, 0, 1}, {u1, t1}, col}};
    static const uint16_t I[6] = {0, 2, 1, 1, 2, 3};
    const g3::VertexBuffer b = {4, q};
    g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &b, I, &mat});
  };
  const float k = clampf(l.moon, 0.0f, 1.0f);
  constexpr int SEG = 36;
  g3::Vertex d[SEG + 1];
  uint16_t di[SEG * 3];
  const g2::Color mc = rgb(k, k, k);
  d[SEG] = {c, {0, 0, 1}, {0.5f, 0.5f}, mc};
  for (int i = 0; i < SEG; i++) {
    const float a = 2 * PI * (float)i / SEG, x = std::cos(a), y = std::sin(a);
    d[i] = {c + r * (x * rad) + u * (y * rad * m), {0, 0, 1}, {0.5f + x * 0.495f, 0.5f - y * 0.495f}, mc};
    di[i * 3] = (uint16_t)SEG, di[i * 3 + 1] = (uint16_t)i, di[i * 3 + 2] = (uint16_t)((i + 1) % SEG);
  }
  const g3::VertexBuffer db = {SEG + 1, d};
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, SEG * 3, &db, di, &moonMat_});
  if (!mirrored) {
    const float s = rad * 0.55f * std::sin(l.time * 0.05f);
    board(rad * 1.45f, rad * 0.36f, s * 0.6f, -rad * 0.45f, 0.004f, 0.996f, wispMat_, 0xFFFFFFFFu);
    board(rad * 1.25f, rad * 0.24f, -s * 0.8f, rad * 0.34f, 0.996f, 0.004f, wispMat_, 0xFFFFFFFFu);
  }
}
}  // namespace dr
