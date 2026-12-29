#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// M5Stack CoreP4X 向けの設定

#include <cstddef>

// 毎フレーム後の 1 tick 待ちを省く
#define APP_CONFIG_NO_FRAME_YIELD 1

namespace app {

constexpr int DRAW_CORES = 2;   // 両コアで描画する
constexpr int STRIP_ROWS = 24;  // 1 回に描く行数(内蔵 RAM に収まる大きさ)
constexpr size_t ARENA_BYTES = 640 * 1024;  // 3D レンダラーの作業領域(2 面分確保する)

}  // namespace app

#endif
