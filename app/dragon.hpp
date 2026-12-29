#pragma once
// 電龍: 曲線にそって泳ぐ胴、装甲の頭、脚、背びれ、ひげ
#include "common.hpp"

namespace dr {

// 体の一点の位置と向き。f は頭の方、u は背の方
struct Joint {
  vec3f p, f, r, u;
  float rad, s;  // 太さと、頭 0 .. 尾 1
};

// 姿の見せ方。胴は頭から順に morph の位置まで次の姿に変わる
struct Look {
  float morph;       // 0..1: ここより頭側が次の姿
  int before, after; // 0: 黒鉄, 1: 光の線, 2: 黄金
  float pulse;       // 溝の光の強さ
  float surge;       // 体を走る強い光の位置 (0..1、範囲外なら無し)
  float jaw;         // 口の開き (rad)
};

class Dragon {
 public:
  static constexpr int RINGS = 76, SIDES = 10;
  static constexpr float LENGTH = 27.0f;

  bool init();
  // 頭が経路の u にあるときの姿を計算する
  void pose(float u, float time, const Look &look);
  // 頂点を作る。eye から見えない裏側の面は省く
  void skin(const vec3f &eye);
  // 0, 2 番の素材 body / panel は独自シェーダーつき
  struct Materials {
    const g3::Material *body[3], *panel[3], *line, *ribbon;
  };
  void put(g3::Graphics3D &g, const Materials &m, bool mirrored);

  const Joint &joint(int i) const { return joints_[i]; }
  const Joint &head() const { return joints_[0]; }
  vec3f eyePoint(int side) const;
  float glowAt(float s) const;

  // 泳ぐ経路。time ではなく経路上の位置だけで決まる
  static vec3f path(float u);
  static constexpr float DIVE_IN = -0.8f, CLIMB = 45.5f;

 private:
  static constexpr int FLAT_MAX = 3 * 1100;
  void tri(const vec3f &a, const vec3f &b, const vec3f &c, float ga, float gb, float gc, bool closed = false);
  void face(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, float g0, float g1);
  void tube(const vec3f &a, const vec3f &b, float ra, float rb, int sides, float ga, float gb);
  void buildHead(float time);
  void buildTrim(float time);
  void buildWhiskers(float time);
  int styleAt(float s) const { return s < look_.morph ? look_.after : look_.before; }
  void putRange(g3::Graphics3D &g, const g3::VertexBuffer &vb, const uint16_t *idx, int first, int count,
                const g3::Material *m, g3::PrimitiveType type);

  Joint joints_[RINGS];
  Look look_ = {};
  float time_ = 0;
  vec3f eye_ = {};
  g3::Vertex *bodyV_ = nullptr, *flatV_ = nullptr, *whiskV_ = nullptr;
  uint16_t *bodyI_[2] = {}, *flatI_[2] = {}, *lineI_ = nullptr, *flatLineI_ = nullptr, *whiskI_ = nullptr;
  int flatN_ = 0, headMain_ = 0, headFlat_ = 0, whiskN_ = 0;
  int flatOf_[RINGS + 1] = {};  // 輪ごとの付属物の、最初の頂点
};
}  // namespace dr
