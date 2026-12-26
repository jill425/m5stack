// ============================================================
//  遊戲的圖片和平滑的形狀
//  圖片在 assets/sprites.bin（由 tools/ui_art/ 從 iPad 版的 3D 模型產生）。
//  這裡直接寫入畫布的記憶體，所以畫布一定是 320x240、16 位元。
// ============================================================
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "sprite_ids.h"

namespace art {

struct Mip { uint16_t w, h; int16_t ax, ay; uint32_t off; };
struct Head { uint16_t ppu64, flags; Mip m[2]; };
struct State { uint16_t* buf = nullptr; const uint8_t* pack = nullptr; int n = 0; };
inline State& st() { static State s; return s; }
static const int W = 320, H = 240;

// buf：畫布的記憶體。pack：sprites.bin。
inline void begin(void* buf, const uint8_t* pack) {
  st().buf = (uint16_t*)buf; st().pack = pack;
  st().n = pack && pack[0] == 0x53 && pack[1] == 0x50 ? pack[2] | pack[3] << 8 : 0;
}
inline bool ready(int id) { return st().buf && id >= 0 && id < st().n; }
inline const Head& head(int id) { return *(const Head*)(st().pack + 4 + id * sizeof(Head)); }
inline float ppu(int id) { return ready(id) ? head(id).ppu64 / 64.0f : 1; }

// 畫布裡的顏色：高位元組在前面
inline uint16_t sw(uint16_t c) { return c << 8 | c >> 8; }
// 混合 2 個顏色。a：0 到 255，255 = 全部是 c
inline uint16_t mix(uint16_t d, uint16_t c, int a) {
  int r = (d >> 11) + ((((c >> 11) - (d >> 11)) * a) >> 8), g = ((d >> 5) & 63) + (((((c >> 5) & 63) - ((d >> 5) & 63)) * a) >> 8), b = (d & 31) + ((((c & 31) - (d & 31)) * a) >> 8);
  return r << 11 | g << 5 | b;
}
inline void blend(int x, int y, uint16_t c, int a) {
  if (a <= 0 || (unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) return;
  uint16_t& d = st().buf[y * W + x];
  d = a >= 255 ? sw(c) : sw(mix(sw(d), c, a));
}

struct Fx {
  bool mirror = false;        // 左右相反
  int clipBottom = H;         // 這條線下面不畫
  uint16_t tint = 0xFFFF;     // 加上這個顏色
  int amount = 0;             // 加多少：0 到 255
  int alpha = 255;            // 透明度
};

// 畫一張圖片。(x, y) 是圖片的基準點（通常是腳下）。k：放大幾倍。
inline void put(int id, float x, float y, float k, const Fx& fx = Fx()) {
  if (!ready(id) || k <= 0.01f || k > 8) return;
  const Head& hd = head(id);
  int lv = k <= 0.5f ? 1 : 0;
  if (lv) k *= 2;
  const Mip& m = hd.m[lv];
  if (fabsf(k - 1) < 0.02f) k = 1;
  const uint16_t* col = (const uint16_t*)(st().pack + m.off);
  const uint8_t* al = (hd.flags & 1) ? nullptr : (const uint8_t*)(col + m.w * m.h);
  float ax = fx.mirror ? m.w - m.ax : m.ax;
  int x0 = (int)floorf(x - ax * k + 0.5f), y0 = (int)floorf(y - m.ay * k + 0.5f);
  int w = (int)(m.w * k + 0.5f), h = (int)(m.h * k + 0.5f);
  if (w < 1 || h < 1) return;
  int xa = x0 < 0 ? 0 : x0, xb = x0 + w > W ? W : x0 + w, ya = y0 < 0 ? 0 : y0, yb = y0 + h;
  if (yb > H) yb = H;
  if (yb > fx.clipBottom) yb = fx.clipBottom;
  if (xa >= xb || ya >= yb) return;
  uint32_t step = (uint32_t)(65536.0f * m.w / w), vstep = (uint32_t)(65536.0f * m.h / h);
  bool plain = fx.amount == 0 && fx.alpha >= 255;
  for (int dy = ya; dy < yb; dy++) {
    uint32_t sy = ((uint32_t)(dy - y0) * vstep + (vstep >> 1)) >> 16;
    if (sy >= m.h) sy = m.h - 1;
    const uint16_t* c = col + sy * m.w;
    uint16_t* d = st().buf + dy * W;
    if (!al && k == 1 && !fx.mirror) { memcpy(d + xa, c + (xa - x0), (xb - xa) * 2); continue; }
    const uint8_t* a = al ? al + sy * m.w : nullptr;
    uint32_t u = (uint32_t)(xa - x0) * step + (step >> 1);
    for (int dx = xa; dx < xb; dx++, u += step) {
      uint32_t sx = u >> 16;
      if (sx >= m.w) sx = m.w - 1;
      if (fx.mirror) sx = m.w - 1 - sx;
      int av = a ? a[sx] : 255;
      if (av < 10) continue;
      if (plain && av > 245) { d[dx] = c[sx]; continue; }
      uint16_t p = sw(c[sx]);
      if (fx.amount) p = mix(p, fx.tint, fx.amount);
      av = av * fx.alpha >> 8;
      d[dx] = sw(mix(sw(d[dx]), p, av));
    }
  }
}
// s：1 個遊戲單位是幾個像素
inline void at(int id, float x, float y, float s, const Fx& fx = Fx()) { put(id, x, y, s / ppu(id), fx); }

// 平滑的圓
inline void disc(float cx, float cy, float r, uint16_t c, int alpha = 255) {
  if (!st().buf || r <= 0) return;
  int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1), y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W - 1) x1 = W - 1; if (y1 > H - 1) y1 = H - 1;
  float in = (r - 0.7f) * (r - 0.7f);
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    float d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
    if (r > 1 && d2 <= in) { blend(x, y, c, alpha); continue; }
    float k = r + 0.5f - sqrtf(d2);
    if (k > 0) blend(x, y, c, (int)(alpha * (k > 1 ? 1 : k)));
  }
}
// 平滑的圓環
inline void ring(float cx, float cy, float r, float th, uint16_t c, int alpha = 255) {
  if (!st().buf) return;
  int x0 = (int)(cx - r - 2), x1 = (int)(cx + r + 2), y0 = (int)(cy - r - 2), y1 = (int)(cy + r + 2);
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W - 1) x1 = W - 1; if (y1 > H - 1) y1 = H - 1;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    float d = fabsf(sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r), k = th * 0.5f + 0.5f - d;
    if (k > 0) blend(x, y, c, (int)(alpha * (k > 1 ? 1 : k)));
  }
}
// 平滑、可以透明的圓角方塊
inline void panel(int x, int y, int w, int h, int r, uint16_t c, int alpha = 255) {
  if (!st().buf) return;
  if (r * 2 > h) r = h / 2;
  if (r * 2 > w) r = w / 2;
  for (int j = 0; j < h; j++) {
    int yy = y + j;
    if ((unsigned)yy >= (unsigned)H) continue;
    int e = j < r ? r - j : (j >= h - r ? j - (h - r) + 1 : 0);          // 到圓角中心的距離
    for (int i = 0; i < w; i++) {
      int xx = x + i, f = i < r ? r - i : (i >= w - r ? i - (w - r) + 1 : 0), a = alpha;
      if ((unsigned)xx >= (unsigned)W) continue;
      if (e && f) {
        float k = r + 0.5f - sqrtf((e - 0.5f) * (e - 0.5f) + (f - 0.5f) * (f - 0.5f));
        if (k <= 0) continue;
        if (k < 1) a = (int)(alpha * k);
      }
      blend(xx, yy, c, a);
    }
  }
}
// 上下漸層。用交錯的 2 個顏色，漸層才不會有條紋。
inline void vgrad(int y0, int y1, const uint8_t top[3], const uint8_t bottom[3]) {
  if (!st().buf) return;
  for (int y = y0 < 0 ? 0 : y0; y < y1 && y < H; y++) {
    float t = y1 - y0 > 1 ? (float)(y - y0) / (y1 - y0 - 1) : 0;
    int r = (int)((top[0] + (bottom[0] - top[0]) * t) * 4), g = (int)((top[1] + (bottom[1] - top[1]) * t) * 4), b = (int)((top[2] + (bottom[2] - top[2]) * t) * 4);
    auto q = [&](int o) {
      int R = (r + o * 4) >> 5, G = (g + o * 2) >> 4, B = (b + o * 4) >> 5;
      return sw((uint16_t)((R > 31 ? 31 : R) << 11 | (G > 63 ? 63 : G) << 5 | (B > 31 ? 31 : B)));
    };
    uint16_t c[2] = {q((y & 1) ? 6 : 2), q((y & 1) ? 0 : 4)};
    uint16_t* d = st().buf + y * W;
    for (int x = 0; x < W; x++) d[x] = c[x & 1];
  }
}
inline void hline(int x, int y, int w, uint16_t c) {
  if (!st().buf || (unsigned)y >= (unsigned)H) return;
  if (x < 0) { w += x; x = 0; }
  if (x + w > W) w = W - x;
  uint16_t s = sw(c), *d = st().buf + y * W + x;
  for (int i = 0; i < w; i++) d[i] = s;
}
// 一條橫線，兩端可以不是整數，所以斜的邊緣是平滑的
inline void span(int y, float xl, float xr, uint16_t c) {
  if (!st().buf || (unsigned)y >= (unsigned)H || xr <= 0 || xl >= W || xr <= xl) return;
  if (xl < 0) xl = 0;
  if (xr > W) xr = W;
  int il = (int)ceilf(xl), ir = (int)floorf(xr);
  if (il > ir) { blend(ir, y, c, (int)((xr - xl) * 255)); return; }
  if (il - xl > 0.02f) blend(il - 1, y, c, (int)((il - xl) * 255));
  hline(il, y, ir - il, c);
  if (xr - ir > 0.02f) blend(ir, y, c, (int)((xr - ir) * 255));
}
// 遠方的山。每 480 像素重複一次。
inline void ridge(float scroll, float base, float amp, int bottom, uint16_t c) {
  if (!st().buf) return;
  uint16_t s = sw(c);
  for (int x = 0; x < W; x++) {
    float u = (x + scroll) * 0.01309f;
    float top = base - amp * (0.5f + 0.3f * sinf(u * 2 + 1) + 0.14f * sinf(u * 5 + 2.3f) + 0.06f * sinf(u * 11));
    int yi = (int)floorf(top);
    blend(x, yi, c, (int)((1 - (top - yi)) * 255));
    for (int y = yi + 1 < 0 ? 0 : yi + 1; y < bottom && y < H; y++) st().buf[y * W + x] = s;
  }
}
// 整個畫面變暗或變亮
inline void veil(uint16_t c, int alpha) {
  if (!st().buf) return;
  for (int i = 0; i < W * H; i++) st().buf[i] = sw(mix(sw(st().buf[i]), c, alpha));
}

}  // namespace art
