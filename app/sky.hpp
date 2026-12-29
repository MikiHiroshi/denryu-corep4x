#pragma once
// 空: 起動時に計算して作る雲の全天画像、月、光の粒の絵
#include "common.hpp"

namespace dr {

constexpr float MOON_EL = 0.30f, MOON_R = 0.255f;  // 月の仰角と視半径 (rad)。方角は -Z
constexpr float SKY_DIST = 90.0f;

class Sky {
 public:
  bool init();
  struct Light {
    float flash, az;      // 稲光とその方角
    float moon;           // 月の明るさ
    float time;
  };
  // eye を中心に、進行方向 az のまわりの空だけを描く
  void put(g3::Graphics3D &g, const vec3f &eye, float az, bool mirrored, const Light &l);

  const g2::Texture &glow() const { return glowTex_; }
  const g2::Texture &environment() const { return envTex_; }

 private:
  static constexpr int W = 2048, H = 512, MW = 256, EW = 128, EH = 64, GW = 64, CW = 256, CH = 64;
  g2::Texture skyTex_ = {}, moonTex_ = {}, glowTex_ = {}, envTex_ = {}, wispTex_ = {};
  g3::Shader skyShader_ = {};
  g3::Material skyMat_ = {}, moonMat_ = {}, wispMat_ = {};
};
}  // namespace dr
