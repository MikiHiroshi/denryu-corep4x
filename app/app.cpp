// 電龍 DENRYU - M5Stack CoreP4X と ShapoGFX のためのリアルタイム 3D ショー
//
// 赤い月の海から装甲の龍が雷とともに現れ、宝珠を追って天へ昇る 64 秒。
// モデル、空、月、質感はすべて起動時にプログラムで作る。
//
// 操作: 傾ける = 視点が動く / タップ = 雷を落とす / ドラッグ = 視点を回す
// シリアルのコマンド:
//   seek 秒     その場面へ飛ぶ
//   hold 0|1    時間を止める
//   tap X Y     そこに雷を落とす
//   stats       処理時間とレンダラーの使用量
//   sky|mirror|sea|dragon|glow 0|1   描くものを減らして速度を比べる
#include "app.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "pointer_events.hpp"
#include "show.hpp"

namespace app {
namespace {
dr::Show *show = nullptr;
bool ready = false;
PointerEvents events;
int downX, downY, lastX, lastY;
float downAt;
bool moved;

void command(const char *line) {
  float t;
  int x, y;
  char name[12];
  if (!ready) return;
  if (std::sscanf(line, "seek %f", &t) == 1) show->seek(t);
  else if (std::sscanf(line, "hold %d", &x) == 1) show->hold(x != 0);
  else if (std::sscanf(line, "tap %d %d", &x, &y) == 2) show->tap(x, y);
  else if (!std::strncmp(line, "stats", 5)) show->stats();
  else if (std::sscanf(line, "%11s %d", name, &x) == 2) show->feature(name, x != 0);
}
}  // namespace

void setup(int width, int height) {
  void *mem = platform::alloc(sizeof(dr::Show), platform::Memory::LARGE);
  if (!mem) return;
  show = new (mem) dr::Show;
  ready = show->init(width, height);
  if (!ready) std::printf("denryu: out of memory\n");
  hooks.command = command;
  hooks.present = [] { if (ready) show->present(); };
}

void update(const Frame &f) {
  if (!ready) return;
  const Pointer &p = f.pointer;
  switch (events.next(p)) {
    case PointerEvents::DOWN:
      downX = lastX = p.x, downY = lastY = p.y, downAt = f.time, moved = false;
      break;
    case PointerEvents::MOVE:
      if (std::abs(p.x - downX) + std::abs(p.y - downY) > 12) moved = true;
      if (moved) show->drag((float)(p.x - lastX), (float)(p.y - lastY));
      lastX = p.x, lastY = p.y;
      break;
    case PointerEvents::UP:
      if (!moved && f.time - downAt < 0.6f) show->tap(downX, downY);
      break;
    default: break;
  }
  const float dt = f.dt > 0.2f ? 0.2f : f.dt;
  if (f.imuValid) show->tilt(f.accel, dt);
  show->update(dt);
}

void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core) {
  if (!ready) {
    g.clear(shapoco::gfx2d::Colors::BLACK);
    return;
  }
  show->draw(g, y, rows, core);
}
}  // namespace app
