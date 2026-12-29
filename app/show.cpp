#include "show.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>

#include "gen/text_images.hpp"
#include "shapoco/gfx2d/fonts.hpp"

namespace dr {
namespace {
// 時間割 (秒)
constexpr float EMERGE = 6.0f, CHASE = 18.0f, LOW = 29.0f, GHOST = 39.0f, RISE = 50.5f, FLASH_OUT = 60.2f;
struct Strike { float t, x, z, power; };
constexpr Strike STRIKES_AT[] = {{3.0f, -9, -22, 0.6f},  {5.9f, 0.5f, 1.5f, 1.3f}, {6.25f, -1.5f, 3, 0.9f}, {12.4f, 13, -16, 0.7f},
                                 {17.9f, -7, -6, 0.9f},  {28.9f, 5, -9, 1.0f},     {33.6f, -8, -13, 0.8f},  {38.9f, 0, -3, 1.3f},
                                 {47.2f, 6, -8, 1.3f},   {47.6f, -6, -7, 1.0f},    {52.4f, 9, -18, 0.9f},   {55.4f, -9, -19, 1.0f},
                                 {58.0f, 6, -20, 1.0f},  {59.9f, 0, -17, 1.6f}};
struct Chapter { float t; const g2::Texture *kanji; const char *latin; };
const Chapter CHAPTERS[] = {{7.2f, &CHAPTER0, "AWAKENING"}, {18.6f, &CHAPTER1, "PURSUIT"}, {29.6f, &CHAPTER2, "SEA ROAR"},
                            {40.0f, &CHAPTER3, "PHANTOM"}, {51.0f, &CHAPTER4, "ASCENSION"}};
uint32_t micros() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
// カットの切り替わり
constexpr float CUTS[] = {EMERGE, CHASE, LOW, GHOST, RISE};
}  // namespace

bool Show::init(int w, int h) {
  w_ = w, h_ = h;
  using platform::Memory;
  for (Scene &s : scene_) {
    void *arena = platform::alloc(app::ARENA_BYTES, Memory::LARGE);
    if (!arena) return false;
    g3::Config cfg = g3::defaultConfig((int16_t)w, (int16_t)h, arena, app::ARENA_BYTES);
    cfg.renderContexts = app::DRAW_CORES;
    cfg.spanCapacity = 1024;
    s.g3d.init(cfg);
    s.g3d.setClearColor({0, 0, 0, 1});
    s.seaShader = {nullptr, seaSpan, &s.sea, 0};
    // ALPHA にすると、海の下に描いた逆さの景色をシェーダーが読める
    s.seaMat = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::ALPHA, 0, 0, 0, g3::MaterialFlags::DOUBLE_SIDED};
    s.seaMat.shader = &s.seaShader;
  }
  uint16_t *cap[2];
  uint32_t *relief[2], *glow[2];
  for (int i = 0; i < 2; i++) {
    // 画素ごとに読む表は速い内蔵 RAM に置く
    cap[i] = (uint16_t *)platform::alloc(MATCAP * MATCAP * 2, i ? Memory::LARGE : Memory::FAST);
    relief[i] = (uint32_t *)platform::alloc(RELIEF * RELIEF * 4, i ? Memory::LARGE : Memory::FAST);
    glow[i] = (uint32_t *)platform::alloc(64 * 4, Memory::FAST);
    if (!cap[i] || !relief[i] || !glow[i]) return false;
    makeMatcap(cap[i], i == 1), makeGlow(glow[i], i == 1);
  }
  makeScaleRelief(relief[0]), makePanelRelief(relief[1]);
  int8_t *waves = (int8_t *)platform::alloc(WAVE * WAVE * 2, Memory::FAST);
  quadV_ = (g3::Vertex *)platform::alloc(sizeof(g3::Vertex) * QUADS * 4, Memory::LARGE);
  quadI_ = (uint16_t *)platform::alloc(QUADS * 6 * 2, Memory::LARGE);
  if (!waves || !quadV_ || !quadI_ || !dragon_.init() || !sky_.init()) return false;
  makeWaves(waves), waves_ = waves;
  for (int i = 0; i < QUADS; i++) {
    static const int Q[6] = {0, 1, 2, 1, 3, 2};
    for (int k = 0; k < 6; k++) quadI_[i * 6 + k] = (uint16_t)(i * 4 + Q[k]);
  }

  // 0, 1: 胴 (黒鉄, 黄金)  2, 3: 頭と刃 (黒鉄, 黄金)
  const g3::Material plain = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, 0};
  for (int i = 0; i < 4; i++) {
    armor_[i] = {cap[i & 1], relief[i >> 1], glow[i & 1]};
    armorShader_[i] = {armorVertex, armorSpan, &armor_[i], g3::ShaderFlags::UV};
    armorMat_[i] = plain, armorMat_[i].shader = &armorShader_[i];
    if (i >= 2) armorMat_[i].flags = g3::MaterialFlags::DOUBLE_SIDED;
  }
  addMat_ = plain, addMat_.blendMode = g3::BlendMode::ADD;
  addMat_.flags = g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED;
  lineMat_ = pointMat_ = addMat_;
  glowMat_ = addMat_, glowMat_.texture = &sky_.glow(), glowMat_.flags |= g3::MaterialFlags::TEXTURE;
  orbMat_ = plain, orbMat_.texture = &sky_.environment(), orbMat_.flags = g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP;
  mats_ = {{&armorMat_[0], nullptr, &armorMat_[1]}, {&armorMat_[2], nullptr, &armorMat_[3]}, &lineMat_, &addMat_};
  restart();
  return true;
}

void Show::restart() {
  nextStrike_ = 0;
  while (nextStrike_ < STRIKES && STRIKES_AT[nextStrike_].t < t_) nextStrike_++;
  for (Bolt &b : bolts_) b.age = 99;
  for (Ripple &r : ripples_) r.power = 0;
  for (Spark &s : sparks_) s.life = 0;
  flash_ = 0, surge_ = 9;
}

// ---------------------------------------------------------------------------
// 操作

void Show::strike(const vec3f &to, float power) {
  const float side = rnd_.range(-7.0f, 7.0f);
  bolts_[nextBolt_] = {{to.x + side, 34.0f, to.z - 4.0f}, to, 0, rnd_.next()};
  nextBolt_ = (nextBolt_ + 1) % BOLTS;
  ripples_[nextRipple_] = {to.x, to.z, 0.3f, 1.5f * power};
  nextRipple_ = (nextRipple_ + 1) % RIPPLES;
  flash_ = clampf(flash_ + power, 0.0f, 1.5f);
  flashAz_ = std::atan2(to.x - eye_.x, -(to.z - eye_.z));
  surge_ = -0.15f;  // 龍の体にも光が走る
  shake_ = power;
  for (int i = 0; i < 46; i++) {
    const float a = rnd_.range(0, 2 * PI), v = rnd_.range(1.0f, 5.5f);
    sparks_[nextSpark_] = {{to.x, 0.1f, to.z}, {std::cos(a) * v, rnd_.range(3.0f, 11.0f), std::sin(a) * v}, 1, rnd_.range(0.5f, 1.4f), false};
    nextSpark_ = (nextSpark_ + 1) % SPARKS;
  }
}

void Show::tap(int x, int y) {
  // 触れた方向の海面に落とす。空に触れたときは、その方角の沖に落とす
  const float sx = ((float)x - (float)w_ / 2) / focal_, sy = ((float)h_ / 2 - (float)y) / focal_;
  const vec3f d = fwd_ + right_ * sx + up_ * sy;
  float k = 20.0f;
  if (d.y < -0.05f) k = clampf(eye_.y / -d.y, 5.0f, 32.0f);
  strike({eye_.x + d.x * k, 0, eye_.z + d.z * k}, 1.2f);
}

void Show::drag(float dx, float dy) {
  dragAz_ -= dx * 0.006f, dragEl_ = clampf(dragEl_ + dy * 0.004f, -0.35f, 0.75f), idle_ = 0;
}

void Show::tilt(const float a[3], float dt) {
  const float n = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  if (n < 0.3f) return;
  const float x = a[0] / n, y = a[1] / n;
  if (!tiltSet_) restX_ = x, restY_ = y, tiltSet_ = true;
  // ゆっくり今の持ち方に慣れるので、どんな姿勢でも使える
  const float slow = clampf(dt * 0.10f, 0.0f, 1.0f), fast = clampf(dt * 7.0f, 0.0f, 1.0f);
  restX_ += (x - restX_) * slow, restY_ += (y - restY_) * slow;
  tiltX_ += (clampf(x - restX_, -0.6f, 0.6f) - tiltX_) * fast;
  tiltY_ += (clampf(y - restY_, -0.6f, 0.6f) - tiltY_) * fast;
}

// ---------------------------------------------------------------------------
// 演出

Look Show::look(float t) const {
  Look l = {0, 0, 0, 0.85f, surge_, 0.16f + 0.08f * std::sin(t * 1.7f)};
  if (t >= GHOST) l.before = 0, l.after = 1, l.morph = smooth(GHOST + 0.2f, GHOST + 2.6f, t) * 1.02f;
  if (t >= 46.9f) l.before = 1, l.after = 2, l.morph = smooth(47.2f, 49.4f, t) * 1.02f;
  if (t >= 49.5f) l.before = l.after = 2;
  // 吠える場面では口を大きく開く
  l.jaw += 0.50f * (bump((t - 9.6f) * 1.1f) + bump((t - 24.2f) * 0.8f) + bump((t - 34.5f) * 1.0f) + bump((t - 49.6f) * 0.9f));
  l.pulse = clampf(0.75f + 0.25f * std::sin(t * 2.2f) + flash_ * 0.3f, 0.0f, 1.0f);
  return l;
}

Show::Camera Show::direct(float t) const {
  const Joint &h = dragon_.head();
  const vec3f mid = dragon_.joint(26).p;
  if (t < EMERGE) return {{-1.5f + 0.25f * t, 1.5f + 0.06f * t, 21.0f - 0.5f * t}, {0.2f, 5.0f, -10.0f}, 56};
  if (t < CHASE) {
    const float k = (t - EMERGE) / (CHASE - EMERGE), a = mix(-0.32f, 0.50f, k), d = mix(17.5f, 15.5f, k);
    const float follow = smooth(0, 3, t - EMERGE);
    return {{d * std::sin(a), mix(1.5f, 3.6f, k), d * std::cos(a)}, g3::lerp({0, 3.2f, 0}, h.p * 0.35f + mid * 0.25f + vec3f{0, 1.8f, 0}, follow), 60};
  }
  if (t < LOW) {
    // 頭の斜め前を、後ずさりしながら飛ぶ
    const float k = (t - CHASE) / (LOW - CHASE), side = mix(4.2f, -3.6f, smooth(0.25f, 0.8f, k));
    const vec3f f = g3::normalize({h.f.x, h.f.y * 0.4f, h.f.z}), r = g3::normalize(g3::cross({0, 1, 0}, f));
    vec3f eye = h.p + f * mix(7.2f, 5.4f, k) + r * side + vec3f{0, 1.1f - 1.8f * bump((k - 0.55f) * 4), 0};
    eye.y = eye.y < 0.8f ? 0.8f : eye.y;
    return {eye, h.p - f * 2.2f + vec3f{0, 0.1f, 0}, 58};
  }
  if (t < GHOST) {
    const float k = (t - LOW) / (GHOST - LOW);
    return {{mix(-3.5f, 3.0f, k), 0.85f, 14.0f - 2.0f * k}, h.p * 0.6f + mid * 0.2f + vec3f{0, 1.2f, -1.0f}, 72};
  }
  if (t < RISE) {
    const float k = (t - GHOST) / (RISE - GHOST), a = 0.35f + 2 * PI * smooth(0, 1, k) - 0.35f * k;
    const float d = mix(16.0f, 13.5f, k);
    return {{d * std::sin(a), 6.5f + 3.0f * std::sin(k * PI), d * std::cos(a)}, h.p * 0.3f + mid * 0.2f + vec3f{0, 2.4f, 0}, 60};
  }
  const float k = smooth(0, 9.5f, t - RISE);
  vec3f at = h.p * 0.55f + dragon_.joint(20).p * 0.45f;
  at.y = clampf(at.y, 3.0f, 60.0f);
  return {{mix(3.0f, 0.0f, k), mix(2.2f, 1.6f, k), mix(17.0f, 24.0f, k)}, at, mix(60.0f, 64.0f, k)};
}

void Show::moveSparks(float dt) {
  const float t = t_;
  if (t > EMERGE + 0.6f && t < FLASH_OUT) sparkDebt_ += dt * (t > 54.0f ? 28.0f : (t > GHOST && t < RISE ? 170.0f : 85.0f));
  while (sparkDebt_ >= 1) {
    sparkDebt_ -= 1;
    const Joint &j = dragon_.joint((int)rnd_.range(0, Dragon::RINGS - 0.01f));
    if (j.p.y < 0) continue;
    const float a = rnd_.range(0, 2 * PI);
    const vec3f o = j.r * std::sin(a) + j.u * std::cos(a);
    sparks_[nextSpark_] = {j.p + o * (j.rad * 1.1f), o * rnd_.range(0.4f, 1.8f) - j.f * rnd_.range(0.0f, 1.6f), 1, rnd_.range(0.7f, 2.2f), t > 47.5f};
    nextSpark_ = (nextSpark_ + 1) % SPARKS;
  }
  for (Spark &s : sparks_) {
    if (s.life <= 0) continue;
    s.life -= dt / s.span;
    s.p = s.p + s.v * dt;
    s.v.y -= (s.v.y > 2.0f ? 9.0f : 0.5f) * dt;
    if (s.p.y < 0) s.life = 0;
  }
}

void Show::update(float dt) {
  if (!hold_) t_ += dt;
  clock_ += dt;
  if (t_ >= LENGTH) t_ = 0, restart();
  while (nextStrike_ < STRIKES && t_ >= STRIKES_AT[nextStrike_].t) {
    const Strike &s = STRIKES_AT[nextStrike_++];
    strike({s.x, 0, s.z}, s.power);
  }
  flash_ *= std::exp(-dt * 4.2f), shake_ *= std::exp(-dt * 6.0f);
  surge_ += dt * 0.85f;
  for (Bolt &b : bolts_) b.age += dt;
  for (Ripple &r : ripples_) {
    r.radius += dt * 11.0f, r.power *= std::exp(-dt * 1.5f);
    if (r.power < 0.02f) r.power = 0;
  }
  idle_ += dt;
  if (idle_ > 4) dragAz_ *= std::exp(-dt * 1.5f), dragEl_ *= std::exp(-dt * 1.5f);

  mark_ = micros(), frames_++;
  dragon_.pose(t_ - EMERGE - 0.3f, t_, look(t_));
  lap(POSE);
  orb_ = Dragon::path(t_ - EMERGE - 0.3f + 1.05f) + vec3f{0, 0.5f + 0.25f * std::sin(t_ * 2.1f), 0};
  moveSparks(dt);

  // カメラ。指と傾きの分だけ、見ている点のまわりを回る
  const Camera c = direct(t_);
  const float az = dragAz_ + tiltX_ * 1.3f, el = dragEl_ - tiltY_ * 0.8f;
  vec3f o = c.eye - c.at;
  const float ca = std::cos(az), sa = std::sin(az), flat = std::sqrt(o.x * o.x + o.z * o.z);
  const float e0 = std::atan2(o.y, flat), len = g3::length(o), e1 = clampf(e0 + el, -1.2f, 1.25f);
  const float k = len * std::cos(e1) / (flat > 0.01f ? flat : 0.01f);
  o = {(o.x * ca + o.z * sa) * k, len * std::sin(e1), (o.z * ca - o.x * sa) * k};
  eye_ = c.at + o;
  eye_.y += shake_ * 0.22f * std::sin(clock_ * 71.0f);
  if (eye_.y < 0.6f) eye_.y = 0.6f;
  fwd_ = g3::normalize(c.at - eye_);
  right_ = g3::normalize(g3::cross(fwd_, {0, 1, 0})), up_ = g3::cross(right_, fwd_);
  mark_ = micros();
  dragon_.skin(eye_);
  lap(POSE);
  const float fov = c.fov * PI / 180;
  focal_ = (float)h_ / 2 / std::tan(fov / 2);

  built_ = shown_ ^ 1;
  Scene &s = scene_[built_];
  if (s.rendering) s.g3d.endRender(), s.rendering = false;
  s.g3d.setPerspectiveProjection(fov, (float)w_ / (float)h_, 0.25f, 200.0f);
  build(s);
}

// ---------------------------------------------------------------------------
// 絵を組み立てる

void Show::addQuad(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, float v0, float v1, g2::Color col) {
  if (quads_ >= QUADS) return;
  g3::Vertex *v = quadV_ + quads_++ * 4;
  v[0] = {a, {0, 1, 0}, {0.01f, v0}, col}, v[1] = {b, {0, 1, 0}, {0.99f, v0}, col};
  v[2] = {c, {0, 1, 0}, {0.01f, v1}, col}, v[3] = {d, {0, 1, 0}, {0.99f, v1}, col};
}
void Show::flushQuads(g3::Graphics3D &g) {
  if (!quads_) return;
  const g3::VertexBuffer vb = {(uint16_t)(quads_ * 4), quadV_};
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(quads_ * 6), &vb, quadI_, &glowMat_});
  quads_ = 0;
}
void Show::putBillboard(const vec3f &p, float size, float r, float g, float b) {
  const vec3f x = right_ * size, y = up_ * size;
  addQuad(p - x + y, p + x + y, p - x - y, p + x - y, 0.01f, 0.99f, rgb(r, g, b));
}

void Show::putSea(Scene &s) {
  SeaUniforms &u = s.sea;
  u.eye = eye_, u.fwd = fwd_, u.right = right_, u.up = up_;
  u.focal = focal_, u.cx = (float)w_ / 2, u.cy = (float)h_ / 2, u.time = clock_, u.waves = waves_;
  const vec3f m = {0, 0, -1};
  const float mz = g3::dot(m, fwd_);
  u.moonX = u.cx + focal_ * g3::dot(m, right_) / (mz > 0.15f ? mz : 0.15f);
  u.moonPower = 0.85f * smooth(0.15f, 0.6f, mz) * smooth(0.0f, 4.0f, t_);
  const vec3f f = {std::sin(flashAz_), 0, -std::cos(flashAz_)};
  const float fz = g3::dot(f, fwd_);
  u.flashX = u.cx + focal_ * g3::dot(f, right_) / (fz > 0.2f ? fz : 0.2f);
  u.flash = flash_;
  for (int i = 0; i < RIPPLES; i++) u.ripples[i] = ripples_[i];

  // 画面の水平線から下を、視点の前に立てた 1 枚の板で覆う
  constexpr float D = 50;
  const float t = (float)h_ / 2 / focal_ * 1.02f, x = t * D;
  const float top = clampf(-fwd_.y / up_.y, -t, t) * D;
  if (top <= -x + 0.01f) return;
  g3::Graphics3D &g = s.g3d;
  g.pushState();
  g.loadIdentity();
  const g3::Vertex v[4] = {{{-x, top, -D}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu}, {{x, top, -D}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu},
                           {{-x, -x, -D}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu}, {{x, -x, -D}, {0, 0, 1}, {0, 0}, 0xFFFFFFFFu}};
  static const uint16_t I[6] = {0, 2, 1, 1, 2, 3};
  const g3::VertexBuffer vb = {4, v};
  g.putPrimitive({g3::PrimitiveType::TRIANGLES, 0, 6, &vb, I, &s.seaMat});
  g.popState();
}

void Show::putBolts(bool mirrored) {
  for (const Bolt &b : bolts_) {
    if (b.age >= BOLT_LIFE) continue;
    const float fade = 1 - b.age / BOLT_LIFE, flicker = std::fmod(b.age, 0.13f) < 0.075f ? 1.0f : 0.35f;
    const float k = fade * flicker;
    Random r = {(b.seed ^ (uint32_t)(b.age / 0.09f) * 7919u) | 1u};  // 形はときどき変わる
    // 幹をたどりながら折れ曲がり、ところどころで枝を出す
    const auto run = [&](vec3f from, const vec3f &to, int n, float wild, float width, float power, auto &&self, int depth) -> void {
      vec3f p = from;
      for (int i = 1; i <= n; i++) {
        const float t = (float)i / (float)n;
        vec3f q = g3::lerp(from, to, t);
        if (i < n) q = q + vec3f{r.range(-wild, wild), r.range(-wild, wild) * 0.4f, r.range(-wild, wild) * 0.5f};
        const vec3f x = g3::normalize(g3::cross(q - p, eye_ - p));
        const vec3f a = x * (width * 5.5f), c = x * width;
        addQuad(p - a, p + a, q - a, q + a, 0.45f, 0.55f, rgb(0.16f * k * power, 0.42f * k * power, 0.95f * k * power));
        addQuad(p - c, p + c, q - c, q + c, 0.45f, 0.55f, rgb(k * power, k * power, k * power));
        if (depth && i > 2 && i < n - 1 && r.unit() < 0.24f && !mirrored)
          self(q, q + vec3f{r.range(-7, 7), r.range(-9, -3), r.range(-3, 3)}, 5, wild * 0.6f, width * 0.55f, power * 0.6f, self, 0);
        p = q;
      }
    };
    run(b.from, b.to, 17, 1.15f, 0.17f, 1.0f, run, 1);
    if (!mirrored) putBillboard(b.to + vec3f{0, 0.4f, 0}, 5.0f * fade + 1.5f, 0.35f * k, 0.75f * k, k);
  }
}

void Show::putGlows(g3::Graphics3D &g, bool mirrored) {
  putBolts(mirrored);
  if (t_ > EMERGE - 0.5f && t_ < FLASH_OUT + 0.5f) {
    const bool gold = t_ > 47.4f;
    if (dragon_.head().p.y > 0) {
      const float e = 0.8f + 0.2f * std::sin(t_ * 9) + flash_ * 0.4f;
      for (int side = -1; side <= 1; side += 2) {
        const vec3f p = dragon_.eyePoint(side);
        // 顔の裏側の目は見せない
        if (g3::dot(eye_ - p, dragon_.head().r * (float)side + dragon_.head().f * 0.5f) < 0) continue;
        const vec3f q = p + g3::normalize(eye_ - p) * 0.12f;
        if (gold) putBillboard(q, 0.95f, e, 0.32f * e, 0.12f * e), putBillboard(q, 0.24f, 1, 1, 0.8f);
        else putBillboard(q, 0.95f, e, 0.10f * e, 0.12f * e), putBillboard(q, 0.24f, 1, 0.75f, 0.6f);
      }
    }
    // 体を走る光のにじみ
    if (!mirrored) {
      for (int i = 3; i < Dragon::RINGS - 8; i += 6) {
        const Joint &j = dragon_.joint(i);
        const float v = dragon_.glowAt(j.s);
        if (v < 0.45f || j.p.y < 0.2f) continue;
        const float k = (v - 0.4f) * 0.5f;
        putBillboard(j.p, 0.8f + j.rad * 1.6f, gold ? k : k * 0.1f, gold ? k * 0.45f : k * 0.6f, gold ? k * 0.1f : k);
      }
    }
    if (orb_.y > -0.5f) {
      const float e = 0.85f + 0.15f * std::sin(t_ * 12);
      putBillboard(orb_, 2.7f, 0.55f * e, 0.30f * e, 0.75f * e);
      if (!mirrored) putBillboard(orb_, 0.95f, 0.9f, 0.8f, 1);
    }
    // 海から現れるときの水柱の光
    const float splash = bump((t_ - EMERGE - 1.2f) * 0.8f);
    if (splash > 0.03f && !mirrored) putBillboard({0.0f, 0.6f, 3.0f}, 7.0f, 0.10f * splash, 0.42f * splash, 0.60f * splash);
  }
  flushQuads(g);
}

// 宝珠: 空を映す玉と、まわりを回る光の輪
void Show::putOrb(g3::Graphics3D &g, bool mirrored) {
  if (t_ < EMERGE || t_ > FLASH_OUT || orb_.y < 0.3f) return;
  g.setMaterial(orbMat_);
  g.putIcosphere(orb_, 0.40f, mirrored ? 1 : 2);
  if (mirrored) return;
  constexpr int N = 28;
  g3::Vertex v[N];
  uint16_t idx[N];
  const g3::VertexBuffer vb = {N, v};
  for (int k = 0; k < 3; k++) {
    const float a = t_ * (1.6f + 0.5f * (float)k) + (float)k * 2.1f;
    const vec3f x = g3::normalize({std::cos(a), 0.6f * std::sin(a * 0.7f), std::sin(a)}), y = g3::normalize(g3::cross(x, {0.3f, 1.0f, 0.2f * (float)k}));
    for (int i = 0; i < N; i++) {
      const float t = 2 * PI * (float)i / N, r = 0.75f + 0.2f * (float)k;
      v[i] = {orb_ + x * (std::cos(t) * r) + y * (std::sin(t) * r), {0, 1, 0}, {0, 0}, rgb(0.6f, 0.5f, 1.0f)};
      idx[i] = (uint16_t)i;
    }
    g.putPrimitive({g3::PrimitiveType::LINE_LOOP, 0, N, &vb, idx, &lineMat_});
  }
}

void Show::putSparks(g3::Graphics3D &g) {
  // 近くの粒は大きく描く
  static g3::Vertex v[SPARKS];
  static uint16_t idx[SPARKS];
  for (int size = 2; size <= 4; size++) {
    int n = 0;
    for (const Spark &s : sparks_) {
      if (s.life <= 0) continue;
      const float z = g3::dot(s.p - eye_, fwd_);
      const int want = z < 7 ? 4 : (z < 15 ? 3 : 2);
      if (z < 0.5f || want != size) continue;
      const float k = clampf(s.life * 1.6f, 0, 1);
      v[n] = {s.p, {0, 1, 0}, {0, 0}, s.gold ? rgb(k, k * 0.55f, k * 0.12f) : rgb(k * 0.35f, k * 0.85f, k)};
      idx[n] = (uint16_t)n, n++;
    }
    if (!n) continue;
    const g3::VertexBuffer vb = {(uint16_t)n, v};
    g.setPointSize(size);
    g.putPrimitive({g3::PrimitiveType::POINTS, 0, (uint16_t)n, &vb, idx, &pointMat_});
  }
}

void Show::build(Scene &s) {
  g3::Graphics3D &g = s.g3d;
  const float t = t_;
  s.t = t;
  s.white = 0.9f * bump((t - 60.7f) * 1.5f) + (flash_ > 1.0f ? (flash_ - 1.0f) * 0.7f : 0);
  s.black = (1 - smooth(0, 2.2f, t)) + smooth(LENGTH - 1.6f, LENGTH - 0.1f, t);
  for (float c : CUTS) s.black += 0.9f * bump((t - c) * 9.0f);  // カットの継ぎ目は一瞬だけ暗くする
  s.black = clampf(s.black, 0, 1);

  mark_ = micros();
  g.beginScene();
  g.loadIdentity();
  g.lookAt(eye_, eye_ + fwd_);
  const float az = std::atan2(fwd_.x, -fwd_.z);
  const Sky::Light light = {flash_, flashAz_, 0.45f + 0.55f * smooth(0.5f, 4.0f, t), clock_};

  // 奥から順に: 空と逆さの空 → 海に映る龍 → 海面 → 龍と雷
  g.beginLayer(g3::LayerFlags::NO_DEPTH);
  if (on_[SKY] && on_[MIRROR]) sky_.put(g, eye_, az, true, light);
  if (on_[SKY]) sky_.put(g, eye_, az, false, light);
  lap(BUILD_SKY);
  const bool alive = t > EMERGE - 0.4f && t < FLASH_OUT + 0.7f;
  g.beginLayer();
  g.pushState();
  g.scale(1, -1, 1);
  if (alive && on_[MIRROR]) dragon_.put(g, mats_, true);
  if (on_[MIRROR] && on_[GLOW]) putGlows(g, true);
  g.popState();
  g.beginLayer(g3::LayerFlags::NO_DEPTH);
  if (on_[SEA]) putSea(s);
  lap(BUILD_MIRROR);
  g.beginLayer();
  if (alive && on_[DRAGON]) dragon_.put(g, mats_, false);
  lap(BUILD_DRAGON);
  if (on_[GLOW]) putOrb(g, false), putSparks(g), putGlows(g, false);
  g.endScene();
  lap(BUILD_GLOW);
  tris_ = g.getStats().triCount;
  g.beginRender();
  s.rendering = true;
  lap(SORT);
}

// ---------------------------------------------------------------------------
// 描く

void Show::drawText(const Scene &s, g2::Graphics2D &g, int y, int rows) {
  const auto visible = [&](int top, int h) { return top < y + rows && top + h > y; };
  const float t = s.t;
  // 題字: 雷とともに現れ、最後にもう一度浮かぶ
  const float open = smooth(3.0f, 3.25f, t) * (1 - smooth(5.0f, 5.9f, t)), close = smooth(61.0f, 61.5f, t) * (1 - smooth(62.6f, 63.7f, t));
  const float title = open > close ? open : close;
  if (title > 0.01f) {
    const int x = (w_ - TITLE.width) / 2, ty = 58;
    const float hot = close > open ? 0 : 1 - smooth(3.1f, 3.9f, t);
    if (visible(ty - 4, TITLE.height + 8)) {
      g.setOpacity((int)(title * 235));
      g.drawSilhouette(TITLE, x + 4, ty + 4, g2::makeColor(0, 0, 0));
      g.setOpacity((int)(title * 255));
      g.drawSilhouette(TITLE, x, ty, rgb(0.93f, 0.95f + 0.05f * hot, 1.0f));
      g.setOpacity(255);
    }
    g.setFont(&g2::ShapoSansP_s12c09a01w02);
    g.setTextAlign(g2::TextAlign::CENTER);
    g.setOpacity((int)(title * 255));
    g.setTextColor(rgb(1.0f, 0.93f, 0.88f));
    g.setTextShadow(g2::makeColor(0, 0, 0), 1, 1);
    if (visible(430, 20)) g.drawString(w_ / 2, 430, "D  E  N  R  Y  U");
    g.setOpacity(255);
  }
  for (const Chapter &c : CHAPTERS) {
    const float d = t - c.t, k = smooth(0, 0.5f, d) * (1 - smooth(2.6f, 3.5f, d));
    if (k <= 0.01f) continue;
    const int x = w_ - 34 - c.kanji->width, ty = 34 + (int)(10 * (1 - smooth(0, 0.7f, d)));
    if (visible(ty, c.kanji->height + 34)) {
      g.setOpacity((int)(k * 200));
      g.drawSilhouette(*c.kanji, x + 2, ty + 2, g2::makeColor(0, 0, 0));
      g.setOpacity((int)(k * 255));
      g.drawSilhouette(*c.kanji, x, ty, rgb(0.95f, 0.96f, 1.0f));
      g.setFont(&g2::ShapoSansP_s12c09a01w02);
      g.setTextAlign(g2::TextAlign::RIGHT);
      g.setTextColor(rgb(0.95f, 0.55f, 0.42f));
      g.drawString(w_ - 30, ty + c.kanji->height + 12, c.latin);
      g.setOpacity(255);
    }
  }
}

void Show::draw(g2::Graphics2D &g, int y, int rows, int core) {
  const uint32_t began = micros();
  Scene &s = scene_[shown_];
  if (s.black >= 0.995f || !s.rendering) {
    g.clear(g2::Colors::BLACK);
    return;
  }
  s.g3d.render(core, 0, (int16_t)y, (int16_t)w_, (int16_t)rows, g.target());
  if (s.white > 0.02f) g.fillRect(0, y, w_, rows, g2::makeColor(225, 240, 255, (int)(clampf(s.white, 0, 1) * 255)));
  if (s.black > 0.01f) g.fillRect(0, y, w_, rows, g2::makeColor(0, 0, 0, (int)(s.black * 255)));
  drawText(s, g, y, rows);
  drawUs_[core & 1] += micros() - began;
}

void Show::lap(Stage s) {
  const uint32_t now = micros();
  stageUs_[s] += now - mark_, mark_ = now;
}

void Show::feature(const char *name, bool on) {
  static const char *const NAMES[PARTS] = {"sky", "mirror", "sea", "dragon", "glow"};
  for (int i = 0; i < PARTS; i++) {
    if (!std::strcmp(name, NAMES[i])) on_[i] = on;
  }
}

void Show::stats() {
  if (frames_) {
    // 前回の stats からの平均
    const auto ms = [&](uint32_t us) { return (double)us / frames_ / 1000; };
    std::printf("denryu: ms/frame pose %.1f sky %.1f mirror %.1f dragon %.1f glow %.1f sort %.1f | draw %.1f + %.1f\n", ms(stageUs_[POSE]), ms(stageUs_[BUILD_SKY]),
                ms(stageUs_[BUILD_MIRROR]), ms(stageUs_[BUILD_DRAGON]), ms(stageUs_[BUILD_GLOW]), ms(stageUs_[SORT]), ms(drawUs_[0]), ms(drawUs_[1]));
    for (uint32_t &u : stageUs_) u = 0;
    drawUs_[0] = drawUs_[1] = 0, frames_ = 0;
  }
  const g3::Stats st = scene_[shown_].g3d.getStats();
  std::printf("denryu: t %.1f  tris %d (dropped %d)  arena %u / %u  spans %d (dropped %d)  layers %d shaders dropped %d\n", (double)t_, st.triCount,
              st.triDropped, (unsigned)st.arenaUsed, (unsigned)st.arenaSize, st.spanPeak, st.spanDropped, st.layerCount, st.shadersDropped);
}
}  // namespace dr
