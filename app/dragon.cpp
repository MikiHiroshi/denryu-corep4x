#include "dragon.hpp"

#include "app.hpp"

namespace dr {
namespace {
template <class T>
T *take(int n) {
  return (T *)platform::alloc(sizeof(T) * (size_t)n, platform::Memory::LARGE);
}
constexpr int COLS = Dragon::SIDES + 1;  // 継ぎ目の頂点は 2 重に持つ
constexpr int SEG_IDX = Dragon::SIDES * 6, COARSE_IDX = Dragon::SIDES / 2 * 6;
inline vec3f at(const Joint &j, float x, float y, float z) { return j.p + j.r * x + j.u * y + j.f * z; }
}  // namespace

bool Dragon::init() {
  bodyV_ = (g3::Vertex *)platform::alloc(sizeof(g3::Vertex) * RINGS * COLS, platform::Memory::FAST);
  flatV_ = take<g3::Vertex>(FLAT_MAX);
  whiskV_ = take<g3::Vertex>(256);
  for (auto &p : bodyI_) p = take<uint16_t>((RINGS - 1) * SEG_IDX);
  for (auto &p : flatI_) p = take<uint16_t>(FLAT_MAX);
  lineI_ = take<uint16_t>(RINGS * SIDES * 4);
  flatLineI_ = take<uint16_t>(FLAT_MAX / 3 * 4);
  whiskI_ = take<uint16_t>(1024);
  if (!bodyV_ || !flatV_ || !whiskV_ || !bodyI_[0] || !bodyI_[1] || !flatI_[0] || !flatI_[1] || !lineI_ ||
      !flatLineI_ || !whiskI_)
    return false;
  // 鏡像は表裏が逆になるので、逆回りの索引も用意する
  int n = 0, l = 0;
  for (int i = 0; i + 1 < RINGS; i++) {
    for (int j = 0; j < SIDES; j++) {
      const uint16_t a = (uint16_t)(i * COLS + j), b = (uint16_t)(a + 1), c = (uint16_t)(a + COLS), d = (uint16_t)(c + 1);
      const uint16_t q[6] = {a, b, c, b, d, c};
      for (int k = 0; k < 6; k++) bodyI_[0][n + k] = q[k];
      n += 6;
      lineI_[l++] = a, lineI_[l++] = b, lineI_[l++] = a, lineI_[l++] = c;
    }
  }
  // 水に映る方は輪も周も 1 つおきの粗い形にする
  n = 0;
  for (int i = 0; i + 2 < RINGS; i += 2) {
    for (int j = 0; j < SIDES; j += 2) {
      const uint16_t a = (uint16_t)(i * COLS + j), b = (uint16_t)(a + 2), c = (uint16_t)(a + COLS * 2), d = (uint16_t)(c + 2);
      const uint16_t q[6] = {c, b, a, c, d, b};
      for (uint16_t e : q) bodyI_[1][n++] = e;
    }
  }
  for (int i = 0; i < FLAT_MAX; i++) flatI_[0][i] = (uint16_t)i, flatI_[1][i] = (uint16_t)(i / 3 * 3 + 2 - i % 3);
  for (int i = 0; i < FLAT_MAX / 3; i++) {
    const uint16_t a = (uint16_t)(i * 3);
    uint16_t *q = flatLineI_ + i * 4;
    q[0] = a, q[1] = (uint16_t)(a + 1), q[2] = (uint16_t)(a + 1), q[3] = (uint16_t)(a + 2);
  }
  return true;
}

// 海から渦を巻いて現れ、月の前を巡り、最後は天へ昇る
vec3f Dragon::path(float u) {
  const float a = u * 0.62f, rise = smooth(DIVE_IN, 4.2f, u), open = smooth(0.0f, 5.0f, u);
  const float r = mix(3.4f, 8.6f + 2.4f * std::sin(u * 0.73f), open);
  vec3f p = {r * std::sin(a) + 1.2f * std::sin(u * 1.9f) * open,
             4.9f + 2.5f * std::sin(u * 1.13f) + 0.7f * std::sin(u * 2.7f + 1.0f), r * 0.85f * std::cos(a)};
  p.y = mix(-9.0f, p.y, rise);
  const float climb = clampf(u - CLIMB, 0.0f, 12.0f);
  if (climb > 0) {
    const float k = climb * climb / (climb + 2.0f);
    const float in = smooth(0.0f, 7.0f, climb);
    p.x = mix(p.x, 3.4f * std::sin(climb * 1.25f), in);
    p.z = mix(p.z, -8.0f - climb * 1.2f + 3.4f * std::cos(climb * 1.25f), in);
    p.y += k * 3.6f;
  }
  return p;
}

float Dragon::glowAt(float s) const {
  // 頭から尾へ流れる光と、雷に打たれたときの強い光
  const float w = std::sin(s * 24.0f - time_ * 5.0f);
  const float flow = w > 0 ? w * w * w : 0.0f;
  return clampf(look_.pulse * (0.50f + 0.50f * flow) + 1.1f * bump((s - look_.surge) * 7.0f), 0.0f, 1.0f);
}

void Dragon::pose(float u, float time, const Look &look) {
  look_ = look, time_ = time;
  const float ds = LENGTH / (RINGS - 1);
  // 中心線: 経路を頭から逆向きに、等間隔でたどる
  vec3f line[RINGS + 1];
  float at0 = u;
  for (int i = 0; i <= RINGS; i++) {
    const vec3f p = path(at0), q = path(at0 - 0.02f);
    line[i] = p;
    const float speed = g3::length(p - q) * 50.0f;
    at0 -= ds / clampf(speed, 1.0f, 40.0f);
  }
  // 体のうねり
  for (int i = 0; i <= RINGS; i++) {
    const float s = (float)i / (RINGS - 1);
    const vec3f &a = line[i > 0 ? i - 1 : 0], &b = line[i < RINGS ? i + 1 : RINGS];
    const vec3f side = g3::normalize(g3::cross({0.05f, 1.0f, 0.2f}, a - b));
    const float amp = 0.55f * smooth(0.04f, 0.35f, s);
    joints_[i < RINGS ? i : RINGS - 1].p = line[i] + side * (amp * std::sin(s * 17.0f - time * 3.4f));
  }
  vec3f up = {0, 1, 0};
  for (int i = 0; i < RINGS; i++) {
    Joint &j = joints_[i];
    j.s = (float)i / (RINGS - 1);
    const vec3f &a = joints_[i > 0 ? i - 1 : 0].p, &b = joints_[i < RINGS - 1 ? i + 1 : i].p;
    j.f = g3::normalize(a - b);
    // 背は前の輪の向きを引き継ぎつつ、上へ戻ろうとする
    up = up + vec3f{0.0f, 0.12f, 0.03f};
    if (i == 0) up = {0.0f, 1.0f, 0.25f};
    j.u = up = g3::normalize(up - j.f * g3::dot(up, j.f));
    j.r = g3::cross(j.u, j.f);
    j.rad = 0.92f * (0.60f + 0.40f * smooth(0.0f, 0.22f, j.s)) * (1.0f - 0.94f * smooth(0.34f, 1.0f, j.s));
  }

}

void Dragon::skin(const vec3f &eye) {
  eye_ = eye;
  const float time = time_;
  // 胴の頂点。海面より下は海面に押しつぶし、切り口が水際にそろうようにする
  static float cosOf[COLS], sinOf[COLS];
  if (cosOf[0] == 0) {
    for (int k = 0; k < COLS; k++) cosOf[k] = std::cos(2 * PI * (float)k / SIDES), sinOf[k] = std::sin(2 * PI * (float)k / SIDES);
  }
  for (int i = 0; i < RINGS; i++) {
    const Joint &j = joints_[i];
    const float g = glowAt(j.s);
    for (int k = 0; k < COLS; k++) {
      const float c = cosOf[k], s = sinOf[k];
      g3::Vertex &v = bodyV_[i * COLS + k];
      v.normal = j.r * s + j.u * c;
      v.position = j.p + (j.r * (s * 0.92f) + j.u * (c * 1.05f)) * j.rad;
      if (v.position.y < 0) v.position.y = 0;
      v.uv = {(float)k * (160.0f / SIDES), (float)i * 13.0f};
      const float belly = c < -0.3f ? 0.45f : 1.0f;
      v.color = rgb(g * belly, 0.40f + 0.55f * g, 0.65f + 0.35f * g);
    }
  }
  flatN_ = 0;
  buildHead(time);
  headFlat_ = flatN_;
  buildTrim(time);
  buildWhiskers(time);
}

void Dragon::tri(const vec3f &a, const vec3f &b, const vec3f &c, float ga, float gb, float gc, bool closed) {
  if (flatN_ + 3 > FLAT_MAX) return;
  vec3f n = g3::cross(b - a, c - a);
  if (closed && look_.before != 1 && look_.after != 1) {
    // 閉じた形の裏側。水に映る姿でも見えないときだけ省く
    const vec3f v = a - eye_;
    if (g3::dot(n, v) > 0 && n.x * v.x + n.y * (a.y + eye_.y) + n.z * v.z > 0) return;
  }
  n = g3::normalize(n);
  const vec3f *p[3] = {&a, &b, &c};
  const float g[3] = {ga, gb, gc};
  static const g2::vec2f UV[3] = {{3, 3}, {43, 9}, {15, 51}};
  for (int i = 0; i < 3; i++) {
    g3::Vertex &v = flatV_[flatN_++];
    v.position = *p[i];
    if (v.position.y < 0) v.position.y = 0;
    v.normal = n, v.uv = {UV[i].x, UV[i].y};
    v.color = rgb(g[i], 0.40f + 0.55f * g[i], 0.65f + 0.35f * g[i]);
  }
}
// a, b が根元の辺、d, c が先の辺
void Dragon::face(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, float g0, float g1) {
  tri(a, b, c, g0, g0, g1, true);
  tri(a, c, d, g0, g1, g1, true);
}
void Dragon::tube(const vec3f &a, const vec3f &b, float ra, float rb, int sides, float ga, float gb) {
  const vec3f d = g3::normalize(b - a);
  const vec3f x = g3::normalize(g3::cross(std::fabs(d.y) < 0.9f ? vec3f{0, 1, 0} : vec3f{1, 0, 0}, d)), y = g3::cross(d, x);
  vec3f o0 = x;
  for (int i = 1; i <= sides; i++) {
    const float t = 2 * PI * (float)i / (float)sides;
    const vec3f o1 = x * std::cos(t) + y * std::sin(t);
    if (rb > 0.001f) face(a + o0 * ra, a + o1 * ra, b + o1 * rb, b + o0 * rb, ga, gb);
    else tri(a + o0 * ra, a + o1 * ra, b, ga, ga, gb, true);
    o0 = o1;
  }
}

vec3f Dragon::eyePoint(int side) const { return at(joints_[0], (float)side * 0.60f, 0.42f, 1.02f); }

void Dragon::buildHead(float time) {
  const Joint &h = joints_[0];
  const float g = clampf(look_.pulse * 0.62f + 1.0f * bump((0.0f - look_.surge) * 6.0f), 0.0f, 1.0f);
  // 上あごと頭蓋: 断面をつないで作る {z, 半幅, 上端, 下端}
  static const float SKULL[][4] = {{-0.45f, 0.50f, 0.50f, -0.42f}, {0.20f, 0.72f, 0.70f, -0.34f},
                                   {0.80f, 0.66f, 0.66f, -0.24f},  {1.25f, 0.42f, 0.36f, -0.20f},
                                   {1.95f, 0.38f, 0.30f, -0.18f},  {2.45f, 0.34f, 0.42f, -0.12f},
                                   {2.80f, 0.17f, 0.20f, -0.06f}};
  constexpr int S = 7, P = 8;
  const auto ring = [&](const float *q, vec3f *out) {
    const float z = q[0], w = q[1], t = q[2], b = q[3];
    const float x[P] = {0, w * 0.55f, w, w * 0.82f, 0, -w * 0.82f, -w, -w * 0.55f};
    const float y[P] = {t, t * 0.86f, mix(b, t, 0.45f), b, b, b, mix(b, t, 0.45f), t * 0.86f};
    for (int i = 0; i < P; i++) out[i] = at(h, x[i], y[i], z);
  };
  vec3f r0[P], r1[P];
  ring(SKULL[0], r0);
  for (int k = 1; k < S; k++) {
    ring(SKULL[k], r1);
    for (int i = 0; i < P; i++) {
      const int n = (i + 1) % P;
      face(r0[i], r1[i], r1[n], r0[n], g * 0.25f, g * 0.25f);
    }
    for (int i = 0; i < P; i++) r0[i] = r1[i];
  }
  for (int i = 1; i + 1 < P; i++) tri(r0[0], r0[i + 1], r0[i], g * 0.4f, g * 0.4f, g * 0.4f);

  // 下あご: 付け根のまわりに開く
  const float co = std::cos(look_.jaw), si = std::sin(look_.jaw);
  const auto jaw = [&](float x, float y, float z) {
    const float yy = y + 0.25f, zz = z - 0.15f;
    return at(h, x, -0.25f + yy * co - zz * si, 0.15f + yy * si + zz * co);
  };
  static const float JAW[][4] = {{0.10f, 0.52f, -0.24f, -0.50f}, {1.00f, 0.42f, -0.28f, -0.58f},
                                 {1.90f, 0.32f, -0.24f, -0.46f}, {2.55f, 0.14f, -0.14f, -0.30f}};
  for (int k = 0; k < 3; k++) {
    const float *a = JAW[k], *b = JAW[k + 1];
    const vec3f a0 = jaw(-a[1], a[2], a[0]), a1 = jaw(a[1], a[2], a[0]), a2 = jaw(a[1] * 0.5f, a[3], a[0]), a3 = jaw(-a[1] * 0.5f, a[3], a[0]);
    const vec3f b0 = jaw(-b[1], b[2], b[0]), b1 = jaw(b[1], b[2], b[0]), b2 = jaw(b[1] * 0.5f, b[3], b[0]), b3 = jaw(-b[1] * 0.5f, b[3], b[0]);
    face(a0, b0, b1, a1, 0.9f * g + 0.1f, 0.5f * g);  // 口の中は光る
    face(a1, b1, b2, a2, g * 0.2f, g * 0.2f);
    face(a2, b2, b3, a3, g * 0.2f, g * 0.2f);
    face(a3, b3, b0, a0, g * 0.2f, g * 0.2f);
    if (k == 2) face(b0, b3, b2, b1, g * 0.2f, g * 0.2f);
  }
  for (int side = -1; side <= 1; side += 2) {
    const float sx = (float)side;
    // 眉の刃と、頬の刃
    tri(at(h, 0.36f * sx, 0.66f, 1.15f), at(h, 0.80f * sx, 0.52f, 0.72f), at(h, 0.86f * sx, 1.02f, -0.25f), g * 0.3f, g * 0.3f, g);
    tri(at(h, 0.36f * sx, 0.66f, 1.15f), at(h, 0.86f * sx, 1.02f, -0.25f), at(h, 0.42f * sx, 0.72f, 0.35f), g * 0.3f, g, g * 0.3f);
    for (int k = 0; k < 3; k++) {
      const float y = 0.18f - 0.24f * (float)k;
      const vec3f a = at(h, 0.62f * sx, y + 0.12f, 0.45f), b = at(h, 0.58f * sx, y - 0.12f, 0.20f);
      tri(a, b, at(h, (1.28f - 0.12f * (float)k) * sx, y - 0.02f, -0.95f), g * 0.2f, g * 0.2f, g);
    }
    // 枝分かれした角
    const vec3f p0 = at(h, 0.36f * sx, 0.58f, 0.05f), p1 = at(h, 0.66f * sx, 1.18f, -0.60f),
                p2 = at(h, 0.92f * sx, 1.42f, -1.45f), p3 = at(h, 0.80f * sx, 1.95f, -2.35f);
    tube(p0, p1, 0.17f, 0.13f, 5, g * 0.1f, g * 0.3f);
    tube(p1, p2, 0.13f, 0.085f, 5, g * 0.3f, g * 0.6f);
    tube(p2, p3, 0.085f, 0, 5, g * 0.6f, g);
    tube(p1, at(h, 1.02f * sx, 1.92f, -0.72f), 0.10f, 0, 4, g * 0.3f, g);
    tube(p2, at(h, 1.42f * sx, 1.66f, -1.95f), 0.07f, 0, 4, g * 0.6f, g);
  }
  // たてがみ: 首のまわりを後ろへ流れる刃
  for (int ringNo = 0; ringNo < 2; ringNo++) {
    const Joint &n = joints_[ringNo * 3];
    for (int i = 0; i < 11; i++) {
      const float t = ((float)i - 5.0f) * 0.42f + (ringNo ? 0.21f : 0.0f);
      const float c = std::cos(t), s = std::sin(t);
      const float sway = 0.10f * std::sin(time * 6.0f + (float)i * 1.7f);
      const float l = 1.35f + 0.35f * std::sin((float)(i * 5 + ringNo * 3));
      const vec3f a = at(n, 0.56f * std::sin(t - 0.17f), 0.56f * std::cos(t - 0.17f), -0.1f),
                  b = at(n, 0.56f * std::sin(t + 0.17f), 0.56f * std::cos(t + 0.17f), -0.1f);
      const vec3f mid = at(n, 0.80f * s, 0.80f * c, -0.35f * l), tip = at(n, (1.02f + sway) * s, (1.02f + sway) * c, -l);
      tri(a, mid, tip, g * 0.15f, g * 0.2f, g), tri(mid, b, tip, g * 0.2f, g * 0.15f, g), tri(a, b, mid, 0, 0, g * 0.2f);
    }
  }
  headMain_ = flatN_;  // ここから先は水に映さない
  // 牙
  for (int side = -1; side <= 1; side += 2) {
    for (int k = 0; k < 6; k++) {
      const float z = 0.95f + 0.31f * (float)k, w = mix(0.44f, 0.20f, (float)k / 5.0f) * (float)side;
      const float l = k == 4 ? 0.42f : 0.20f;
      tube(at(h, w, -0.12f, z), at(h, w * 0.96f, -0.14f - l, z + 0.05f), 0.065f, 0, 3, 0.35f, 0.35f);
      if (k < 5) tube(jaw(w * 0.82f, -0.24f, z + 0.12f), jaw(w * 0.8f, -0.02f + (k == 4 ? 0.14f : 0.0f), z + 0.14f), 0.055f, 0, 3, 0.35f, 0.35f);
    }
  }
}

void Dragon::buildTrim(float time) {
  for (int i = 0; i < RINGS; i++) {
    flatOf_[i] = flatN_;
    const Joint &j = joints_[i];
    if (i >= 5 && i < RINGS - 3) {
      // 背びれ
      const Joint &n = joints_[i + 1];
      const float h = (i & 1 ? 0.62f : 1.0f) * (0.28f + j.rad * 0.72f), g = glowAt(j.s);
      const vec3f a = j.p + j.u * (j.rad * 1.0f), b = n.p + n.u * (n.rad * 1.0f);
      const vec3f tip = n.p + n.u * (n.rad + h) - n.f * (0.55f * h + 0.1f);
      const vec3f w = j.r * (0.10f * (j.rad + 0.2f));
      tri(a + w, b + w, tip, g * 0.1f, g * 0.1f, g), tri(b - w, a - w, tip, g * 0.1f, g * 0.1f, g);
      tri(a - w, a + w, tip, g * 0.1f, g * 0.1f, g);
    }
    // 4 本の脚
    if (i == 15 || i == 37) {
      const float g = glowAt(j.s), k = j.rad;
      for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side, sw = 0.28f * std::sin(time * 3.4f + sx * 0.9f + (float)i);
        const vec3f p0 = at(j, 0.62f * k * sx, -0.35f * k, 0), p1 = at(j, 1.55f * k * sx, -0.55f * k, -1.05f * k + sw),
                    p2 = at(j, 1.75f * k * sx, -1.55f * k, -0.20f * k + sw * 1.6f);
        tube(p0, p1, 0.42f * k, 0.26f * k, 5, g * 0.2f, g * 0.4f);
        tube(p1, p2, 0.26f * k, 0.15f * k, 5, g * 0.4f, g * 0.3f);
        tube(p1, p1 - j.f * (0.9f * k) + j.u * (0.35f * k), 0.18f * k, 0, 4, g * 0.3f, g);  // ひじの刃
        for (int c = 0; c < 4; c++) {
          const float o = c < 3 ? ((float)c - 1.0f) * 0.42f : 0.0f, z = c < 3 ? 0.62f : -0.42f;
          const vec3f q = p2 + j.r * (o * k) + j.f * (z * 0.6f * k) - j.u * (0.05f * k);
          tube(p2, q, 0.12f * k, 0.10f * k, 3, g * 0.2f, g * 0.3f);
          tube(q, q + j.f * (z * 0.75f * k) - j.u * (0.42f * k), 0.10f * k, 0, 3, g * 0.3f, g);
        }
      }
    }
    // 尾の先の刃
    if (i == RINGS - 2) {
      const float g = clampf(glowAt(1.0f) + 0.25f, 0.0f, 1.0f);
      for (int c = -2; c <= 2; c++) {
        const float t = (float)c * 0.5f, l = 2.0f - 0.35f * std::fabs((float)c);
        const vec3f out = j.u * std::cos(t) + j.r * std::sin(t);
        const vec3f a = j.p + out * 0.05f + j.f * 0.5f, m = j.p + out * (0.42f * l) - j.f * (0.35f * l), tip = j.p + out * (0.5f * l) - j.f * l;
        const vec3f w = g3::cross(out, j.f) * 0.07f;
        tri(a, m + w, tip, g * 0.2f, g * 0.5f, g), tri(m - w, a, tip, g * 0.5f, g * 0.2f, g);
        tri(a, tip, j.p - j.f * 0.6f, g * 0.2f, g, g * 0.3f), tri(tip, a, j.p - j.f * 0.6f, g, g * 0.2f, g * 0.3f);
      }
    }
  }
  flatOf_[RINGS] = flatN_;
}

// ひげ: 光の帯。頭の通った跡に引かれるように遅れてなびく
void Dragon::buildWhiskers(float time) {
  const Joint &h = joints_[0];
  constexpr int N = 16;
  int v = 0;
  whiskN_ = 0;
  for (int k = 0; k < 4; k++) {
    const float sx = k & 1 ? 1.0f : -1.0f, big = k < 2 ? 1.0f : 0.62f;
    const vec3f root = at(h, 0.30f * sx, 0.12f - 0.2f * (float)(k >> 1), 2.35f - 0.3f * (float)(k >> 1));
    for (int i = 0; i < N; i++) {
      const float t = (float)i / (N - 1), l = 5.2f * big * t;
      const float wave = std::sin(t * 7.0f - time * 5.0f + (float)k * 1.3f) * 0.55f * t;
      const vec3f p = root + h.r * (sx * (1.5f * big * std::sqrt(t) + 0.4f * wave)) + h.u * (wave + 0.7f * t * big) - h.f * (l - 0.7f * std::sin(t * PI));
      const float w = 0.030f * (1.0f - t) + 0.010f;
      const float g = (1.0f - 0.75f * t) * smooth(0.0f, 0.2f, t + 0.06f) * (0.55f + 0.45f * look_.pulse);
      const bool gold = styleAt(0) == 2;
      const g2::Color c = gold ? rgb(g, g * 0.55f, g * 0.15f) : rgb(g * 0.25f, g * 0.8f, g);
      whiskV_[v++] = {p + h.u * w, {0, 1, 0}, {0, 0}, c};
      whiskV_[v++] = {p - h.u * w, {0, 1, 0}, {0, 0}, c};
      if (i) {
        const uint16_t a = (uint16_t)(v - 4);
        const uint16_t q[6] = {a, (uint16_t)(a + 1), (uint16_t)(a + 2), (uint16_t)(a + 1), (uint16_t)(a + 3), (uint16_t)(a + 2)};
        for (uint16_t e : q) whiskI_[whiskN_++] = e;
      }
    }
  }
}

void Dragon::putRange(g3::Graphics3D &g, const g3::VertexBuffer &vb, const uint16_t *idx, int first, int count,
                      const g3::Material *m, g3::PrimitiveType type) {
  if (count <= 0) return;
  const g3::Primitive p = {type, 0, (uint16_t)count, &vb, idx + first, m};
  g.putPrimitive(p);
}

void Dragon::put(g3::Graphics3D &g, const Materials &m, bool mirrored) {
  using T = g3::PrimitiveType;
  const g3::VertexBuffer body = {(uint16_t)(RINGS * COLS), bodyV_}, flat = {(uint16_t)flatN_, flatV_},
                         whisk = {(uint16_t)(4 * 16 * 2), whiskV_};
  const int side = mirrored ? 1 : 0;
  // すべて水に沈んでいる輪は描かない。同じ姿の輪はまとめて渡す
  const auto sunk = [&](int i) { return joints_[i].p.y < -joints_[i].rad * 1.05f; };
  for (int i = 0; i + 1 < RINGS;) {
    if (sunk(i) && sunk(i + 1)) {
      i++;
      continue;
    }
    const int style = styleAt(joints_[i].s);
    int e = i;
    while (e + 1 < RINGS && styleAt(joints_[e].s) == style && !(sunk(e) && sunk(e + 1))) e++;
    if (style == 1 && mirrored) {
      for (int k = i; k < e; k += 2) putRange(g, body, lineI_, k * SIDES * 4, SIDES * 4, m.line, T::LINES);
    } else if (style == 1) putRange(g, body, lineI_, i * SIDES * 4, (e - i) * SIDES * 4, m.line, T::LINES);
    else if (mirrored) putRange(g, body, bodyI_[1], i / 2 * COARSE_IDX, ((e < RINGS - 2 ? e : RINGS - 2) / 2 - i / 2) * COARSE_IDX, m.body[style], T::TRIANGLES);
    else putRange(g, body, bodyI_[0], i * SEG_IDX, (e - i) * SEG_IDX, m.body[style], T::TRIANGLES);
    const int f0 = flatOf_[i], f1 = flatOf_[e];
    if (mirrored) {
      // 背びれは 1 つおき。脚と尾の刃は残す
      for (int k = i; k < e; k++) {
        const bool keep = k % 2 == 0 || k == 15 || k == 37;
        if (style == 1) break;  // 光の線は胴だけを映す
        if (keep) putRange(g, flat, flatI_[1], flatOf_[k], flatOf_[k + 1] - flatOf_[k], m.panel[style], T::TRIANGLES);
      }
    } else if (style == 1) putRange(g, flat, flatLineI_, f0 / 3 * 4, (f1 - f0) / 3 * 4, m.line, T::LINES);
    else putRange(g, flat, flatI_[side], f0, f1 - f0, m.panel[style], T::TRIANGLES);
    i = e;
  }
  if (joints_[0].p.y > -1.0f) {
    const int style = styleAt(0);
    if (style == 1) putRange(g, flat, flatLineI_, 0, headMain_ / 3 * 4, m.line, T::LINES);
    else putRange(g, flat, flatI_[side], 0, mirrored ? headMain_ : headFlat_, m.panel[style], T::TRIANGLES);
    if (joints_[0].p.y > 0.6f && !mirrored) putRange(g, whisk, whiskI_, 0, whiskN_, m.ribbon, T::TRIANGLES);
  }
}
}  // namespace dr
