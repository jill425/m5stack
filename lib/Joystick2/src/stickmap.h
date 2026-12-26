// 把搖桿的原始數值換成螢幕方向。搖桿怎麼拿都可以，方向由「設定搖桿」學會。
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

struct StickMap {
  uint32_t magic;
  int cx, cy;         // 放開時的數值
  int rx, ry;         // 推到右邊時的數值，減去中間
  int ux, uy;         // 推到上面時的數值，減去中間

  static const uint32_t MAGIC = 0x4A533231;
  static const int MIN_PUSH = 1200;

  // 右和上要在不同的軸，而且推得夠遠
  bool valid() const {
    if (magic != MAGIC) return false;
    bool rIsX = abs(rx) > abs(ry), uIsX = abs(ux) > abs(uy);
    return rIsX != uIsX && abs(rIsX ? rx : ry) >= MIN_PUSH && abs(uIsX ? ux : uy) >= MIN_PUSH;
  }

  // 輸出 -1 到 1。右和下是正的。
  void apply(int rawX, int rawY, float& mx, float& my) const {
    float x = rawX - cx, y = rawY - cy;
    bool rIsX = abs(rx) > abs(ry);
    mx = rIsX ? x / rx : y / ry;
    my = -(rIsX ? y / uy : x / ux);
    float m = sqrtf(mx * mx + my * my);
    const float DEAD = 0.12f;
    if (m < DEAD) { mx = my = 0; return; }
    float k = (m > 1 ? 1.0f : (m - DEAD) / (1 - DEAD)) / m;
    mx *= k; my *= k;
  }
};
