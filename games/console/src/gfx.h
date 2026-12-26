// 遊戲共用的小工具：顏色、亂數、輸入。這個檔案不讀硬體。
#pragma once
#include <stdarg.h>
#include <M5GFX.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "art.h"

static const int SW = 320, SH = 240;
inline uint16_t rgb(int r, int g, int b) { return lgfx::color565(r, g, b); }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float rnd(float a, float b) { return a + (b - a) * (rand() / (RAND_MAX + 1.0f)); }
inline int   rndi(int n) { return rand() % n; }
inline float ease(float rate, float dt) { return 1 - expf(-rate * dt); }

enum Flick : uint8_t { F_NONE, F_LEFT, F_RIGHT, F_UP, F_DOWN };

// 每一格的輸入。x、y 是 -1 到 1，右和下是正的。
struct Pad {
  bool  joy = false;            // 有沒有接搖桿
  float x = 0, y = 0;           // 有搖桿時是搖桿，沒有時是傾斜
  bool  fire = false;           // 按住螢幕，或按住搖桿
  bool  tap = false;            // 這一格點螢幕，或按下搖桿
  Flick flick = F_NONE;         // 在螢幕上滑動，或快速推搖桿
};

// 太空射擊、打雪人、跑酷共用的介面
class Game {
 public:
  // 給聲音、震動、iPad 使用
  enum Event : uint32_t { SHOOT = 1, HIT = 2, KILL = 4, HURT = 8, PICK = 16, POWER = 32, LEVEL = 64, OVER = 128,
                          JUMP = 256, SLIDE = 512, MOVE = 1024, BOSS = 2048, WARN = 4096, BIGKILL = 8192 };
  uint32_t events = 0, score = 0;
  bool over = false;
  virtual ~Game() {}
  virtual void begin(int level) = 0;               // level：0 簡單，1 普通，2 困難
  virtual void update(const Pad& in, float dt) = 0;
  virtual void draw(lgfx::LGFXBase& g) = 0;
  virtual int  json(char* b, int n) const = 0;     // 傳給 iPad 的物件。回傳長度，太長時回傳負數
  virtual int  life() const = 0;                   // 0 到 100
};

// 安全地接上文字
struct JsonOut {
  char* b; int n, len = 0; bool ok = true;
  JsonOut(char* b, int n) : b(b), n(n) { b[0] = 0; }
  void add(const char* f, ...) __attribute__((format(printf, 2, 3))) {
    if (!ok) return;
    va_list a; va_start(a, f);
    int r = vsnprintf(b + len, n - len, f, a);
    va_end(a);
    if (r < 0 || r >= n - len) { ok = false; b[len] = 0; } else len += r;
  }
  int done() const { return ok ? len : -1; }
};

// 平滑的字型：小、中、大。主程式會設定。沒有設定時，用內建的字型。
inline const lgfx::IFont*& gameFont(int i) { static const lgfx::IFont* f[3] = {nullptr, nullptr, nullptr}; return f[i]; }
inline int fontOf(float size) { return size < 1.5f ? 0 : size < 2.8f ? 1 : 2; }
inline void label(lgfx::LGFXBase& g, const char* s, int x, int y, float size, uint16_t c, textdatum_t d = middle_center) {
  const lgfx::IFont* f = gameFont(fontOf(size));
  g.setTextDatum(d); g.setTextColor(c);
  if (!f) { g.setTextSize(size); g.drawString(s, x, y); return; }
  g.setFont(f); g.setTextSize(1); g.drawString(s, x, y); g.setFont(&fonts::Font0);
}
inline int labelWidth(lgfx::LGFXBase& g, const char* s, float size) {
  const lgfx::IFont* f = gameFont(fontOf(size));
  if (!f) { g.setTextSize(size); return g.textWidth(s); }
  g.setFont(f); g.setTextSize(1); int w = g.textWidth(s); g.setFont(&fonts::Font0);
  return w;
}
static const uint16_t HUD_INK = 0x0866;          // 深藍色
// 有陰影的字：在明亮的背景上也看得清楚
inline void labelS(lgfx::LGFXBase& g, const char* s, int x, int y, float size, uint16_t c, textdatum_t d = middle_center) {
  label(g, s, x + 1, y + 1, size, HUD_INK, d); label(g, s, x, y, size, c, d);
}
// 有半透明底色的字
inline void chip(lgfx::LGFXBase& g, const char* s, int cx, int cy, float size, uint16_t c, int alpha = 200) {
  int w = labelWidth(g, s, size) + 16, h = fontOf(size) == 0 ? 20 : fontOf(size) == 1 ? 26 : 38;
  art::panel(cx - w / 2, cy - h / 2, w, h, 8, HUD_INK, alpha);
  label(g, s, cx, cy, size, c);
}
inline void heart(lgfx::LGFXBase& g, int x, int y, uint16_t c) {
  art::disc(x - 3.2f, y - 2, 3.6f, c); art::disc(x + 3.2f, y - 2, 3.6f, c); g.fillTriangle(x - 6, y, x + 6, y, x, y + 7, c);
}
inline void topScore(lgfx::LGFXBase& g, uint32_t score) {
  char b[16]; snprintf(b, sizeof(b), "%lu", (unsigned long)score);
  labelS(g, b, SW - 8, 12, 2, 0xFFFF, middle_right);
}
inline uint16_t tone(const uint8_t c[3], const uint8_t fog[3], float k) {
  return rgb(c[0] + (fog[0] - c[0]) * k, c[1] + (fog[1] - c[1]) * k, c[2] + (fog[2] - c[2]) * k);
}
