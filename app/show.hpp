#pragma once
// 電龍の 64 秒: 時間割、カメラ、雷、光の粒、文字
#include "app.hpp"
#include "dragon.hpp"
#include "shaders.hpp"
#include "sky.hpp"

namespace dr {

constexpr float LENGTH = 64.0f;

class Show {
 public:
  bool init(int w, int h);
  void update(float dt);
  void present() { shown_ = built_; }
  void draw(g2::Graphics2D &g, int y, int rows, int core);

  void seek(float t) { t_ = t; restart(); }
  void hold(bool on) { hold_ = on; }
  void tap(int x, int y);
  void drag(float dx, float dy);
  void tilt(const float accel[3], float dt);
  void stats();
  // 速度を測るために、描くものを減らす: sky, mirror, sea, dragon, glow
  void feature(const char *name, bool on);

 private:
  enum Part { SKY, MIRROR, SEA, DRAGON, GLOW, PARTS };
  bool on_[PARTS] = {true, true, true, true, true};
  enum Stage { POSE, BUILD_SKY, BUILD_MIRROR, BUILD_DRAGON, BUILD_GLOW, SORT, STAGES };
  uint32_t stageUs_[STAGES] = {}, drawUs_[2] = {}, mark_ = 0;
  int frames_ = 0;
  void lap(Stage s);
  struct Camera {
    vec3f eye, at;
    float fov;  // 縦の画角 (度)
  };
  struct Bolt {
    vec3f from, to;
    float age;  // 秒。LIFE を超えたら消える
    uint32_t seed;
  };
  struct Spark {
    vec3f p, v;
    float life, span;
    bool gold;
  };
  // 描いている間に必要なもの。次の絵を作りながら描けるように 2 組持つ
  struct Scene {
    g3::Graphics3D g3d;
    bool rendering = false;
    SeaUniforms sea = {};
    g3::Shader seaShader = {};
    g3::Material seaMat = {};
    float t = 0, white = 0, black = 0;
  };
  static constexpr int BOLTS = 6, SPARKS = 420, STRIKES = 14;
  static constexpr float BOLT_LIFE = 0.55f;

  void restart();
  Camera direct(float t) const;
  Look look(float t) const;
  void strike(const vec3f &to, float power);
  void build(Scene &s);
  void putSea(Scene &s);
  void putBolts(bool mirrored);
  void putBillboard(const vec3f &p, float size, float r, float gg, float b);
  void putGlows(g3::Graphics3D &g, bool mirrored);
  void putOrb(g3::Graphics3D &g, bool mirrored);
  void putSparks(g3::Graphics3D &g);
  void moveSparks(float dt);
  void drawText(const Scene &s, g2::Graphics2D &g, int y, int rows);
  void addQuad(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, float v0, float v1, g2::Color col);
  void flushQuads(g3::Graphics3D &g);

  int w_ = 0, h_ = 0;
  Scene scene_[2];
  int shown_ = 0, built_ = 0;
  float t_ = 0, clock_ = 0;
  bool hold_ = false;
  int nextStrike_ = 0;

  Dragon dragon_;
  Sky sky_;
  ArmorUniforms armor_[4] = {};
  g3::Shader armorShader_[4] = {};
  g3::Material armorMat_[4] = {}, lineMat_ = {}, addMat_ = {}, glowMat_ = {}, orbMat_ = {}, pointMat_ = {};
  Dragon::Materials mats_ = {};
  const int8_t *waves_ = nullptr;

  Bolt bolts_[BOLTS] = {};
  int nextBolt_ = 0;
  Ripple ripples_[RIPPLES] = {};
  int nextRipple_ = 0;
  float flash_ = 0, flashAz_ = 0, surge_ = 9, shake_ = 0;
  Spark sparks_[SPARKS] = {};
  int nextSpark_ = 0;
  float sparkDebt_ = 0;
  Random rnd_ = {20261229};

  // カメラの向き
  vec3f eye_ = {}, fwd_ = {}, right_ = {}, up_ = {};
  float focal_ = 1;
  vec3f orb_ = {};
  // 操作
  float dragAz_ = 0, dragEl_ = 0, idle_ = 99;
  float tiltX_ = 0, tiltY_ = 0, restX_ = 0, restY_ = 0;
  bool tiltSet_ = false;

  static constexpr int QUADS = 400;
  g3::Vertex *quadV_ = nullptr;
  uint16_t *quadI_ = nullptr;
  int quads_ = 0;
  int tris_ = 0;
};
}  // namespace dr
