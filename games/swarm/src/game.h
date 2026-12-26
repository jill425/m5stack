// ============================================================
//  SWARM 的遊戲規則和畫面。
//  這個檔案不讀硬體：輸入用 Input 傳進來，聲音和震動用 events 傳出去。
// ============================================================
#pragma once
#include <M5GFX.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

namespace swarm {

// ===== 可調參數 =====
static const int   START_HP     = 4;       // 開始時的生命
static const int   MAX_HP       = 6;       // 生命的上限
static const float PLAYER_SPEED = 105.0f;  // 移動速度（像素／秒）
static const float FIRE_GAP     = 0.24f;   // 兩次射擊的間隔（秒）
static const float AUTO_PENALTY = 1.45f;   // 自動瞄準時，間隔變長的倍數（1 = 不變）
static const float DASH_COOL    = 1.6f;    // 衝刺的冷卻時間（秒）
// ====================

static const int SW = 320, SH = 240, TOP = 22;   // TOP 以上是分數列
static const int MAX_E = 40, MAX_B = 70, MAX_S = 60, MAX_P = 90;

enum Event : uint32_t {
  EV_SHOT = 1, EV_HIT = 2, EV_KILL = 4, EV_HURT = 8, EV_DASH = 16,
  EV_CLEAR = 32, EV_PICK = 64, EV_BOSS = 128, EV_DEAD = 256, EV_HEAL = 512
};

struct Input {
  float mx = 0, my = 0;      // 搖桿：-1 到 1。右和下是正的。
  bool  click = false;       // 這一格按下搖桿
  bool  aiming = false;      // 手指正在拖曳瞄準
  float ax = 1, ay = 0;      // 瞄準方向（單位向量）
  bool  tap = false;         // 這一格點了螢幕
  int   tx = 0, ty = 0;
};

enum Kind : uint8_t { CHASER, CHARGER, GUNNER, SPLITTER, MINI, BOSS };
struct Enemy  { bool on; Kind k; float x, y, vx, vy, hp, r, t, warn, flash, orbCool; uint8_t st; };
struct Bullet { bool on; float x, y, vx, vy; int pierce; int8_t last; };
struct Shot   { bool on; float x, y, vx, vy; };
struct Part   { bool on; float x, y, vx, vy, life; uint16_t c; };
struct Heart  { bool on; float x, y, life; };

enum Up : uint8_t { RAPID, SPREAD, PIERCE, POWER, SWIFT, ORBIT, DASH, HEAL, UP_N };
struct UpInfo { const char* name; const char* desc; int maxLv; uint8_t r, g, b; };
static const UpInfo UPS[UP_N] = {
  {"RAPID",  "Shoot faster",   5, 255, 210, 60},
  {"SPREAD", "+1 bullet",      4, 90, 220, 255},
  {"PIERCE", "Hit +1 enemy",   3, 190, 130, 255},
  {"POWER",  "More damage",    5, 255, 110, 70},
  {"SWIFT",  "Move faster",    3, 110, 255, 140},
  {"ORBIT",  "+1 blade",       4, 255, 130, 210},
  {"DASH",   "Dash more",      3, 160, 200, 255},
  {"HEART",  "Heal 2",         99, 255, 70, 90},
};

inline float rnd(float a, float b) { return a + (b - a) * (rand() / (RAND_MAX + 1.0f)); }
inline int   rndi(int n) { return rand() % n; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline uint16_t rgb(int r, int g, int b) { return lgfx::color565(r, g, b); }

class Game {
 public:
  enum Phase { FIGHT, CHOOSE, DEAD } phase = FIGHT;
  uint32_t score = 0, events = 0;
  int wave = 0, hp = START_HP, combo = 1;
  int lv[UP_N] = {0};
  float dashCool = 0;

  void begin() {
    phase = FIGHT;
    score = 0; events = 0; wave = 0; hp = START_HP; combo = 1; comboT = 0;
    for (int& l : lv) l = 0;
    clearAll();
    px = SW / 2; py = (SH + TOP) / 2;
    aimX = 1; aimY = 0; faceX = 1; faceY = 0;
    inv = 1.0f; fireT = 0; dashT = 0; dashCool = 0; orbA = 0; shake = 0; clock = 0;
    nextWave();
  }

  // dt 的單位是秒
  void update(const Input& in, float dt) {
    clock += dt;
    if (shake > 0) shake -= dt;
    updateParts(dt);
    if (phase == CHOOSE) { choose(in, dt); return; }
    if (phase == DEAD) return;
    movePlayer(in, dt);
    shoot(in, dt);
    spawnTick(dt);
    moveBullets(dt);
    moveEnemies(dt);
    if (phase == DEAD) return;
    moveShots(dt);
    if (phase == DEAD) return;
    updateHeart(dt);
    if (comboT > 0) { comboT -= dt; if (comboT <= 0) combo = 1; }
    if (toSpawn == 0 && alive() == 0) {
      score += 50 * wave;
      for (auto& s : sh) s.on = false;
      events |= EV_CLEAR;
      rollCards();
      phase = CHOOSE;
    }
  }

  void draw(lgfx::LGFXBase& g) {
    g.fillScreen(0);
    int ox = shake > 0 ? rndi(7) - 3 : 0, oy = shake > 0 ? rndi(7) - 3 : 0;
    uint16_t grid = rgb(0, 36, 85);
    for (int x = 0; x <= SW; x += 32) g.drawFastVLine(x + ox, TOP, SH - TOP, grid);
    for (int y = TOP; y <= SH; y += 31) g.drawFastHLine(0, y + oy, SW, grid);
    for (auto& p : pt) if (p.on) g.fillRect(p.x + ox, p.y + oy, 2, 2, p.c);
    if (heart.on && (heart.life > 2 || blink(8))) drawHeart(g, heart.x + ox, heart.y + oy, rgb(255, 70, 90));
    for (auto& e : en) if (e.on) drawEnemy(g, e, ox, oy);
    for (auto& b : bl) if (b.on)
      g.drawLine(b.x + ox, b.y + oy, b.x - b.vx * 0.03f + ox, b.y - b.vy * 0.03f + oy, rgb(255, 255, 120));
    for (auto& s : sh) if (s.on) {
      g.fillCircle(s.x + ox, s.y + oy, 3, rgb(255, 80, 80));
      g.fillCircle(s.x + ox, s.y + oy, 1, 0xFFFF);
    }
    if (phase != DEAD) drawPlayer(g, ox, oy);
    drawHud(g);
    if (phase == CHOOSE) drawCards(g);
  }

  // 給測試使用
  float playerX() const { return px; }
  float playerY() const { return py; }
  const Enemy* enemies() const { return en; }

 private:
  Enemy en[MAX_E]; Bullet bl[MAX_B]; Shot sh[MAX_S]; Part pt[MAX_P]; Heart heart;
  float px, py, aimX, aimY, faceX, faceY, inv, fireT, dashT, dvx, dvy, orbA, shake, clock;
  float comboT = 0, spawnT = 0, waveMsg = 0;
  int toSpawn = 0, card[3], sel = 1;
  bool stickHeld = false;
  float chooseT = 0;

  bool blink(float hz) const { return ((int)(clock * hz * 2)) & 1; }
  void clearAll() {
    for (auto& e : en) e.on = false;
    for (auto& b : bl) b.on = false;
    for (auto& s : sh) s.on = false;
    for (auto& p : pt) p.on = false;
    heart.on = false;
  }
  int alive() const { int n = 0; for (auto& e : en) n += e.on; return n; }
  bool bossWave() const { return wave % 5 == 0; }

  void nextWave() {
    wave++;
    phase = FIGHT;
    toSpawn = bossWave() ? 1 + wave / 2 : 5 + wave * 2;
    if (toSpawn > 45) toSpawn = 45;
    spawnT = 0.8f;
    waveMsg = 1.6f;
    if (inv < 1.0f) inv = 1.0f;
    if (bossWave()) { spawn(BOSS, SW / 2, TOP + 40); toSpawn--; events |= EV_BOSS; }
  }

  // ---------- 玩家 ----------
  void movePlayer(const Input& in, float dt) {
    float m = sqrtf(in.mx * in.mx + in.my * in.my);
    float mx = in.mx, my = in.my;
    if (m > 1) { mx /= m; my /= m; }
    if (m > 0.15f) { faceX = in.mx / m; faceY = in.my / m; }
    if (inv > 0) inv -= dt;
    if (dashCool > 0) dashCool -= dt;
    if (in.click && dashCool <= 0) {
      dashT = 0.16f;
      dvx = faceX * 430; dvy = faceY * 430;
      dashCool = DASH_COOL * (1.0f - 0.22f * lv[DASH]);
      if (inv < 0.3f) inv = 0.3f;
      events |= EV_DASH;
    }
    if (dashT > 0) {
      dashT -= dt;
      px += dvx * dt; py += dvy * dt;
      burst(px, py, 2, rgb(90, 220, 255), 30);
    } else {
      float sp = PLAYER_SPEED * (1.0f + 0.15f * lv[SWIFT]);
      px += mx * sp * dt; py += my * sp * dt;
    }
    px = clampf(px, 8, SW - 8);
    py = clampf(py, TOP + 8, SH - 8);
  }

  void shoot(const Input& in, float dt) {
    fireT -= dt;
    bool go = in.aiming;
    if (in.aiming) { aimX = in.ax; aimY = in.ay; }
    else {
      float bd = 1e9f; const Enemy* b = nullptr;
      for (auto& e : en) if (e.on && e.warn <= 0) {
        float d = (e.x - px) * (e.x - px) + (e.y - py) * (e.y - py);
        if (d < bd) { bd = d; b = &e; }
      }
      if (b && bd > 0.01f) { float d = sqrtf(bd); aimX = (b->x - px) / d; aimY = (b->y - py) / d; go = true; }
    }
    if (!go || fireT > 0) return;
    fireT = FIRE_GAP * powf(0.84f, lv[RAPID]) * (in.aiming ? 1.0f : AUTO_PENALTY);
    int n = 1 + lv[SPREAD];
    float a0 = atan2f(aimY, aimX);
    for (int i = 0; i < n; i++) {
      float a = a0 + (i - (n - 1) / 2.0f) * 0.15f;
      for (auto& b : bl) if (!b.on) {
        b = {true, px + cosf(a) * 9, py + sinf(a) * 9, cosf(a) * 300, sinf(a) * 300, lv[PIERCE], -1};
        break;
      }
    }
    events |= EV_SHOT;
  }

  void hurt() {
    if (inv > 0 || phase == DEAD) return;
    hp--;
    combo = 1; comboT = 0;
    inv = 1.4f; shake = 0.3f;
    burst(px, py, 14, rgb(255, 80, 80), 110);
    for (auto& s : sh) if (s.on && dist2(s.x, s.y, px, py) < 60 * 60) s.on = false;
    if (hp <= 0) {
      phase = DEAD;
      burst(px, py, 40, rgb(90, 220, 255), 170);
      events |= EV_DEAD;
    } else events |= EV_HURT;
  }

  static float dist2(float x, float y, float a, float b) { return (x - a) * (x - a) + (y - b) * (y - b); }

  // ---------- 敵人 ----------
  Enemy* spawn(Kind k, float x, float y) {
    for (auto& e : en) if (!e.on) {
      static const float HP[] = {1, 2, 3, 4, 1, 45}, R[] = {7, 7, 8, 12, 5, 22};
      e = Enemy();
      e.on = true; e.k = k; e.x = x; e.y = y; e.r = R[k];
      e.hp = HP[k] * (1.0f + (k == BOSS ? 0.14f : 0.06f) * (wave - 1));
      e.warn = k == MINI ? 0 : (k == BOSS ? 1.5f : 0.8f);
      e.t = rnd(0.6f, 1.6f);
      return &e;
    }
    return nullptr;
  }

  void spawnTick(float dt) {
    if (waveMsg > 0) waveMsg -= dt;
    if (toSpawn <= 0) return;
    spawnT -= dt;
    if (spawnT > 0) return;
    if (alive() >= MAX_E - 6) return;   // 留位置給分裂出來的小敵人
    float x = SW / 2, y = SH / 2;
    for (int i = 0; i < 12; i++) {
      x = rnd(14, SW - 14); y = rnd(TOP + 14, SH - 14);
      if (dist2(x, y, px, py) > 85 * 85) break;
    }
    int top = wave < 2 ? 1 : (wave < 3 ? 2 : (wave < 4 ? 3 : 4));
    Kind k = rndi(100) < 40 ? CHASER : (Kind)rndi(top);
    if (spawn(k, x, y)) toSpawn--;
    spawnT = clampf(0.95f - wave * 0.045f, 0.28f, 1.0f) * (bossWave() ? 3.0f : 1.0f);
  }

  void enemyShot(float x, float y, float a, float sp) {
    for (auto& s : sh) if (!s.on) { s = {true, x, y, cosf(a) * sp, sinf(a) * sp}; return; }
  }

  void moveEnemies(float dt) {
    orbA += dt * 3.4f;
    float quick = 1.0f + clampf(wave * 0.025f, 0, 0.6f);
    for (int i = 0; i < MAX_E; i++) {
      Enemy& e = en[i];
      if (!e.on) continue;
      if (e.flash > 0) e.flash -= dt;
      if (e.orbCool > 0) e.orbCool -= dt;
      if (e.warn > 0) { e.warn -= dt; continue; }
      float dx = px - e.x, dy = py - e.y, d = sqrtf(dx * dx + dy * dy) + 0.001f;
      dx /= d; dy /= d;
      e.t -= dt;
      float vx = 0, vy = 0;
      switch (e.k) {
        case CHASER:   vx = dx * 42; vy = dy * 42; break;
        case MINI:     vx = dx * 66; vy = dy * 66; break;
        case SPLITTER: vx = dx * 25; vy = dy * 25; break;
        case CHARGER:  // 0 靠近，1 停住並瞄準，2 衝過去
          if (e.st == 0) { vx = dx * 30; vy = dy * 30; if (e.t <= 0) { e.st = 1; e.t = 0.55f; } }
          else if (e.st == 1) { if (e.t <= 0) { e.st = 2; e.t = 0.6f; e.vx = dx * 200; e.vy = dy * 200; } }
          else { vx = e.vx; vy = e.vy; if (e.t <= 0) { e.st = 0; e.t = rnd(1.0f, 1.8f); } }
          break;
        case GUNNER: {
          float s = d > 125 ? 34 : (d < 85 ? -34 : 0);
          vx = dx * s - dy * 16; vy = dy * s + dx * 16;
          if (e.t <= 0) { enemyShot(e.x, e.y, atan2f(dy, dx), 95); e.t = rnd(1.6f, 2.5f); }
          break;
        }
        case BOSS:     // 輪流：向四周射擊，然後對玩家射擊
          vx = dx * 24; vy = dy * 24;
          if (e.t <= 0) {
            if (e.st % 2 == 0) for (int n = 0; n < 12; n++) enemyShot(e.x, e.y, n * 0.5236f + e.st * 0.13f, 75);
            else for (int n = -1; n <= 1; n++) enemyShot(e.x, e.y, atan2f(dy, dx) + n * 0.22f, 115);
            e.st++;
            e.t = 1.5f;
          }
          break;
      }
      e.x = clampf(e.x + vx * quick * dt, e.r, SW - e.r);
      e.y = clampf(e.y + vy * quick * dt, TOP + e.r, SH - e.r);
      for (int j = 0; j < i; j++) {   // 敵人不會疊在一起
        Enemy& o = en[j];
        if (!o.on || o.warn > 0 || o.k == BOSS) continue;
        float ex = e.x - o.x, ey = e.y - o.y, r = (e.r + o.r) * 0.8f, q = ex * ex + ey * ey;
        if (q < r * r && q > 0.01f) {
          float l = sqrtf(q), push = (r - l) * 0.25f / l;
          e.x += ex * push; e.y += ey * push; o.x -= ex * push; o.y -= ey * push;
        }
      }
      if (e.orbCool <= 0) for (int n = 0; n < lv[ORBIT]; n++) {
        float bx, by; blade(n, bx, by);
        if (dist2(bx, by, e.x, e.y) < (e.r + 5) * (e.r + 5)) { e.orbCool = 0.35f; damage(i, 1.0f + 0.35f * lv[POWER]); break; }
      }
      if (e.on && dist2(e.x, e.y, px, py) < (e.r + 5) * (e.r + 5)) { hurt(); if (phase == DEAD) return; }
    }
  }

  void blade(int n, float& x, float& y) const {
    float a = orbA + n * 6.2832f / lv[ORBIT];
    x = px + cosf(a) * 27; y = py + sinf(a) * 27;
  }

  void damage(int i, float d) {
    Enemy& e = en[i];
    e.hp -= d; e.flash = 0.08f;
    if (e.hp > 0) { events |= EV_HIT; return; }
    static const int PTS[] = {10, 20, 30, 40, 5, 500};
    e.on = false;
    score += PTS[e.k] * combo;
    comboT = 2.0f;
    if (++kills >= 4) { kills = 0; if (combo < 9) combo++; }
    burst(e.x, e.y, e.k == BOSS ? 45 : 9, color(e.k), e.k == BOSS ? 170 : 100);
    events |= EV_KILL;
    float x = e.x, y = e.y;
    Kind k = e.k;
    if (k == SPLITTER) for (int n = 0; n < 3; n++) spawn(MINI, x + rnd(-9, 9), y + rnd(-9, 9));
    if (k == BOSS) shake = 0.5f;
    if (!heart.on && k != MINI && (k == BOSS || rndi(100) < 3)) heart = {true, x, y, 8};
  }
  int kills = 0;

  void moveBullets(float dt) {
    float dmg = 1.0f + 0.35f * lv[POWER];
    for (auto& b : bl) {
      if (!b.on) continue;
      b.x += b.vx * dt; b.y += b.vy * dt;
      if (b.x < 0 || b.x > SW || b.y < TOP || b.y > SH) { b.on = false; continue; }
      for (int i = 0; i < MAX_E; i++) {
        Enemy& e = en[i];
        if (!e.on || e.warn > 0 || b.last == i) continue;
        if (dist2(b.x, b.y, e.x, e.y) < (e.r + 3) * (e.r + 3)) {
          b.last = i;
          damage(i, dmg);
          if (b.pierce-- <= 0) { b.on = false; break; }
        }
      }
    }
  }

  void moveShots(float dt) {
    for (auto& s : sh) {
      if (!s.on) continue;
      s.x += s.vx * dt; s.y += s.vy * dt;
      if (s.x < 0 || s.x > SW || s.y < TOP || s.y > SH) { s.on = false; continue; }
      if (inv <= 0 && dist2(s.x, s.y, px, py) < 7 * 7) { s.on = false; hurt(); if (phase == DEAD) return; }
    }
  }

  void updateHeart(float dt) {
    if (!heart.on) return;
    heart.life -= dt;
    if (heart.life <= 0) { heart.on = false; return; }
    if (dist2(heart.x, heart.y, px, py) < 16 * 16) {
      heart.on = false;
      if (hp < MAX_HP) hp++;
      events |= EV_HEAL;
    }
  }

  // ---------- 火花 ----------
  void burst(float x, float y, int n, uint16_t c, float sp) {
    for (auto& p : pt) {
      if (n <= 0) return;
      if (p.on) continue;
      float a = rnd(0, 6.2832f), v = rnd(0.2f, 1.0f) * sp;
      p = {true, x, y, cosf(a) * v, sinf(a) * v, rnd(0.2f, 0.55f), c};
      n--;
    }
  }
  void updateParts(float dt) {
    for (auto& p : pt) if (p.on) {
      p.x += p.vx * dt; p.y += p.vy * dt; p.life -= dt;
      if (p.life <= 0 || p.y < TOP) p.on = false;
    }
  }

  // ---------- 選升級 ----------
  void rollCards() {
    int pool[UP_N], n = 0;
    for (int i = 0; i < UP_N; i++)
      if (lv[i] < UPS[i].maxLv && !(i == HEAL && hp >= MAX_HP)) pool[n++] = i;
    for (int c = 0; c < 3; c++) {
      if (n == 0) { card[c] = HEAL; continue; }   // 全部升到最高級
      int r = rndi(n);
      card[c] = pool[r];
      pool[r] = pool[--n];
    }
    sel = 1; stickHeld = true; chooseT = 0;
  }
  void choose(const Input& in, float dt) {
    chooseT += dt;
    if (fabsf(in.mx) < 0.3f) stickHeld = false;
    else if (!stickHeld && fabsf(in.mx) > 0.6f) {
      stickHeld = true;
      sel = (sel + (in.mx > 0 ? 1 : 2)) % 3;
      events |= EV_HIT;
    }
    if (chooseT < 0.5f) return;   // 防止誤觸
    bool ok = in.click;
    if (in.tap && in.ty >= 78 && in.ty < 192)
      for (int i = 0; i < 3; i++) if (in.tx >= cardX(i) && in.tx < cardX(i) + 96) { sel = i; ok = true; }
    if (!ok) return;
    int u = card[sel];
    if (u == HEAL) { hp += 2; if (hp > MAX_HP) hp = MAX_HP; }
    else lv[u]++;
    events |= EV_PICK;
    nextWave();
  }
  static int cardX(int i) { return 8 + i * 104; }

  // ---------- 畫面 ----------
  static uint16_t color(Kind k) {
    switch (k) {
      case CHASER:   return rgb(255, 80, 160);
      case CHARGER:  return rgb(255, 160, 40);
      case GUNNER:   return rgb(190, 110, 255);
      case SPLITTER: return rgb(80, 230, 110);
      case MINI:     return rgb(150, 255, 150);
      default:       return rgb(255, 60, 60);
    }
  }

  void drawEnemy(lgfx::LGFXBase& g, const Enemy& e, int ox, int oy) {
    int x = e.x + ox, y = e.y + oy, r = e.r;
    uint16_t c = color(e.k);
    if (e.warn > 0) {   // 出現前的警告
      if (blink(6)) { g.drawLine(x - 5, y - 5, x + 5, y + 5, c); g.drawLine(x - 5, y + 5, x + 5, y - 5, c); }
      g.drawCircle(x, y, r + (int)(e.warn * 14), c);
      return;
    }
    if (e.flash > 0) c = 0xFFFF;
    switch (e.k) {
      case CHASER: case MINI:
        g.fillTriangle(x, y - r, x - r, y, x + r, y, c);
        g.fillTriangle(x, y + r, x - r, y, x + r, y, c);
        break;
      case CHARGER: {
        if (e.st == 1 && blink(10)) c = 0xFFFF;   // 快要衝了
        float a = e.st == 2 ? atan2f(e.vy, e.vx) : atan2f(py - e.y, px - e.x);
        tri(g, x, y, a, r + 2, c);
        break;
      }
      case GUNNER: {
        float a = atan2f(py - e.y, px - e.x);
        g.fillRect(x - r + 1, y - r + 1, r * 2 - 2, r * 2 - 2, c);
        g.fillCircle(x + cosf(a) * r, y + sinf(a) * r, 3, 0xFFFF);
        break;
      }
      case SPLITTER:
        g.fillCircle(x, y, r, c);
        g.fillCircle(x - 4, y - 3, 3, 0); g.fillCircle(x + 5, y - 1, 3, 0); g.fillCircle(x - 1, y + 5, 3, 0);
        break;
      case BOSS: {
        g.fillCircle(x, y, r, c);
        g.fillCircle(x, y, r - 5, 0);
        g.fillCircle(x + (px > e.x ? 4 : -4), y + (py > e.y ? 4 : -4), 8, c);
        for (int i = 0; i < 8; i++) tri(g, x + cosf(clock + i * 0.785f) * r, y + sinf(clock + i * 0.785f) * r, clock + i * 0.785f, 6, c);
        float full = 45 * (1.0f + 0.14f * (wave - 1));
        g.drawRect(60, SH - 9, 200, 6, 0xFFFF);
        g.fillRect(61, SH - 8, 198 * clampf(e.hp / full, 0, 1), 4, rgb(255, 60, 60));
        break;
      }
    }
  }

  static void tri(lgfx::LGFXBase& g, float x, float y, float a, float r, uint16_t c) {
    g.fillTriangle(x + cosf(a) * r, y + sinf(a) * r, x + cosf(a + 2.5f) * r, y + sinf(a + 2.5f) * r,
                   x + cosf(a - 2.5f) * r, y + sinf(a - 2.5f) * r, c);
  }

  void drawPlayer(lgfx::LGFXBase& g, int ox, int oy) {
    for (int n = 0; n < lv[ORBIT]; n++) {
      float x, y; blade(n, x, y);
      g.fillCircle(x + ox, y + oy, 4, rgb(255, 130, 210));
      g.fillCircle(x + ox, y + oy, 1, 0xFFFF);
    }
    if (inv > 0 && blink(9)) return;
    tri(g, px + ox, py + oy, atan2f(aimY, aimX), 10, rgb(90, 220, 255));
    g.fillCircle(px + ox, py + oy, 3, 0xFFFF);
    if (dashCool <= 0) g.drawCircle(px + ox, py + oy, 12, rgb(0, 110, 170));   // 可以衝刺
  }

  static void drawHeart(lgfx::LGFXBase& g, int x, int y, uint16_t c) {
    g.fillCircle(x - 3, y - 2, 3, c);
    g.fillCircle(x + 3, y - 2, 3, c);
    g.fillTriangle(x - 6, y, x + 6, y, x, y + 7, c);
  }

  void drawHud(lgfx::LGFXBase& g) {
    char b[24];
    g.fillRect(0, 0, SW, TOP - 1, 0);
    g.drawFastHLine(0, TOP - 1, SW, rgb(0, 110, 170));
    for (int i = 0; i < hp; i++) drawHeart(g, 10 + i * 16, 9, rgb(255, 70, 90));
    g.setTextColor(0xFFFF);
    g.setTextSize(1);
    snprintf(b, sizeof(b), "WAVE %d", wave);
    g.setTextDatum(middle_center);
    g.drawString(b, 140, 11);
    if (combo > 1) {
      snprintf(b, sizeof(b), "x%d", combo);
      g.setTextColor(rgb(255, 210, 60));
      g.setTextSize(2);
      g.drawString(b, 190, 11);
    }
    snprintf(b, sizeof(b), "%lu", (unsigned long)score);
    g.setTextColor(0xFFFF);
    g.setTextSize(2);
    g.setTextDatum(top_right);
    g.drawString(b, SW - 4, 3);
    if (phase == FIGHT && waveMsg > 0) {
      snprintf(b, sizeof(b), bossWave() ? "BOSS" : "WAVE %d", wave);
      g.setTextDatum(middle_center);
      g.setTextSize(3);
      g.setTextColor(bossWave() ? rgb(255, 60, 60) : rgb(90, 220, 255));
      g.drawString(b, SW / 2, 105);
    }
  }

  void drawCards(lgfx::LGFXBase& g) {
    char b[24];
    g.setTextDatum(middle_center);
    g.fillRect(0, 40, SW, 170, 0);
    g.setTextSize(2);
    g.setTextColor(rgb(90, 220, 255));
    g.drawString("SELECT AN UPGRADE", SW / 2, 58);
    for (int i = 0; i < 3; i++) {
      const UpInfo& u = UPS[card[i]];
      uint16_t c = rgb(u.r, u.g, u.b);
      int x = cardX(i), y = 78;
      if (i == sel) {
        g.fillRoundRect(x, y, 96, 114, 8, rgb(36, 72, 85));
        g.drawRoundRect(x + 1, y + 1, 94, 112, 7, c);
      }
      g.drawRoundRect(x, y, 96, 114, 8, i == sel ? 0xFFFF : rgb(110, 110, 85));
      if (card[i] == HEAL) drawHeart(g, x + 48, y + 24, c);
      else tri(g, x + 48, y + 26, -1.5708f, 13, c);
      g.setTextColor(c);
      g.setTextSize(2);
      g.drawString(u.name, x + 48, y + 56);
      g.setTextColor(0xFFFF);
      g.setTextSize(1);
      g.drawString(u.desc, x + 48, y + 78);
      if (card[i] != HEAL) {
        snprintf(b, sizeof(b), "LEVEL %d / %d", lv[card[i]] + 1, u.maxLv);
        g.setTextColor(rgb(180, 180, 170));
        g.drawString(b, x + 48, y + 98);
      }
    }
    g.setTextColor(0xFFFF);
    g.drawString("Press the stick, or tap a card.", SW / 2, 202);
  }
};

}  // namespace swarm
