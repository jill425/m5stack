// 遊戲共用的小工具：顏色、亂數、輸入。這個檔案不讀硬體。
#pragma once
#include <stdarg.h>
#include <M5GFX.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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

inline void label(lgfx::LGFXBase& g, const char* s, int x, int y, float size, uint16_t c, textdatum_t d = middle_center) {
  g.setTextDatum(d); g.setTextSize(size); g.setTextColor(c); g.drawString(s, x, y);
}
inline void heart(lgfx::LGFXBase& g, int x, int y, uint16_t c) {
  g.fillCircle(x - 3, y - 2, 3, c); g.fillCircle(x + 3, y - 2, 3, c); g.fillTriangle(x - 6, y, x + 6, y, x, y + 7, c);
}
inline void topScore(lgfx::LGFXBase& g, uint32_t score) {
  char b[16]; snprintf(b, sizeof(b), "%lu", (unsigned long)score);
  label(g, b, SW - 6, 5, 2, 0xFFFF, top_right);
}
