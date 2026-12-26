// ============================================================
//  打雪人：雪人從雪堆後面跑出來丟雪球。用準星瞄準，丟雪球打倒它們
//  座標：眼睛在 (0, 1.7, 0)，z 向前
// ============================================================
#pragma once
#include "gfx.h"

class SnowGame : public Game {
 public:
  enum Kind : uint8_t { MAN, HELMET, BIG, GOLD };
  enum State : uint8_t { RISE, UP, WINDUP, DOWN, DEAD };
  struct Enemy { bool on; Kind k; State s; uint8_t id, slot; float x, z, up, t, stay, hp, flash; bool thrown; };
  struct Ball { bool on, enemy; uint8_t id; float x, y, z, vx, vy, vz, t, T; };
  static const int MAXE = 6, MAXB = 12, NSLOT = 9, MAX_HP = 5;
  static constexpr float EYE = 1.7f, AX = 0.62f, AY = 0.34f;

  static void slotPos(int i, float& x, float& z) {
    static const float P[NSLOT][2] = {{-4.2f, 10}, {0, 9.5f}, {4.2f, 10}, {-7.5f, 15}, {-2.6f, 15.5f}, {2.6f, 15.5f}, {7.5f, 15}, {-6, 21}, {6, 21}};
    x = P[i][0]; z = P[i][1];
  }

  void begin(int lv) override {
    level = lv; events = score = 0; over = false;
    for (auto& e : en) e.on = false;
    for (auto& b : ba) b.on = false;
    ax = ay = 0; hp = MAX_HP; t = 0; spawnT = 1; coolT = 0; wave = 1; kills = 0; combo = 0; hurtT = 0;
  }
  int life() const override { return hp * 100 / MAX_HP; }

  void update(const Pad& in, float dt) override {
    if (over) return;
    t += dt; if (coolT > 0) coolT -= dt; if (hurtT > 0) hurtT -= dt;
    // 搖桿控制速度，傾斜控制位置
    if (in.joy) { ax += in.x * 2.1f * dt; ay += in.y * 2.1f * dt; }
    else { ax += (in.x - ax) * ease(11, dt); ay += (in.y - ay) * ease(11, dt); }
    static const float PULL[] = {3.2f, 1.2f, 0}, REACH[] = {0.30f, 0.18f, 0.10f};
    if (PULL[level] > 0) {                              // 準星自動靠近敵人
      const Enemy* b = nearest(0.32f);
      if (b) { float ex, ey; aimAt(b->x, height(*b) * b->up * 0.6f, b->z, ex, ey); ax += (ex - ax) * PULL[level] * dt; ay += (ey - ay) * PULL[level] * dt; }
    }
    ax = clampf(ax, -1, 1); ay = clampf(ay, -1, 1);

    if ((in.tap || in.fire) && coolT <= 0) {
      coolT = in.tap ? 0.2f : 0.34f;
      float dx = ax * AX, dy = -ay * AY;
      const Enemy* b = nearest(REACH[level]);           // 夠近時，直接對準敵人
      if (b) { dx = b->x / b->z; dy = (height(*b) * b->up * 0.6f - EYE) / b->z; }
      for (auto& o : ba) if (!o.on) { o = Ball(); o.on = true; o.id = ++ids; o.y = EYE; o.vz = 38; o.vx = dx * 38; o.vy = dy * 38; break; }
      events |= SHOOT;
    }

    // ---- 雪人 ----
    static const int UPN[] = {2, 3, 4}; static const float STAY[] = {3.6f, 2.7f, 2.0f};
    int alive = 0; for (auto& e : en) alive += e.on && e.s != DEAD;
    int most = UPN[level] + wave / 4; if (most > MAXE) most = MAXE;
    spawnT -= dt;
    if (spawnT <= 0 && alive < most) { spawnEnemy(STAY[level]); spawnT = rnd(0.35f, 1.0f) * (1.15f - clampf(wave * 0.05f, 0, 0.6f)); }
    for (auto& e : en) {
      if (!e.on) continue;
      e.t += dt; if (e.flash > 0) e.flash -= dt;
      if (e.k == GOLD && e.s != DEAD) { e.x += (e.slot & 1 ? -5 : 5) * dt; if (fabsf(e.x) > 11) e.on = false; }
      switch (e.s) {
        case RISE: e.up += dt * 3.2f; if (e.up >= 1) { e.up = 1; e.s = UP; e.t = 0; } break;
        case UP:
          if (!e.thrown && e.k != GOLD && e.t > e.stay * 0.45f) { e.s = WINDUP; e.t = 0; events |= WARN; }
          else if (e.t > e.stay) { e.s = DOWN; }
          break;
        case WINDUP: if (e.t > (level == 0 ? 1.0f : level == 1 ? 0.75f : 0.55f)) { throwAt(e); e.thrown = true; e.s = UP; e.t = e.stay * 0.6f; } break;
        case DOWN: e.up -= dt * 3; if (e.up <= 0) e.on = false; break;
        case DEAD: e.up -= dt * 2.4f; if (e.up <= 0) e.on = false; break;
      }
    }

    // ---- 雪球 ----
    for (auto& b : ba) {
      if (!b.on) continue;
      b.t += dt;
      float oz = b.z;
      if (b.enemy) {
        float k = b.t / b.T;                            // 從雪人飛到臉上
        if (k >= 1) {
          b.on = false; hp--; combo = 0; hurtT = 0.6f; events |= HURT;
          if (hp <= 0) { hp = 0; over = true; events |= OVER; return; }
        }
        continue;
      }
      b.x += b.vx * dt; b.y += b.vy * dt; b.z += b.vz * dt;
      bool hit = false;
      for (auto& c : ba) if (c.on && c.enemy) {         // 打掉飛來的雪球
        float cx, cy, cz; where(c, cx, cy, cz);
        float lim = 0.8f + (level == 0 ? 0.6f : 0.2f);
        if (cz > oz - 1 && cz < b.z + 1.2f && fabsf(b.x - cx) < lim && fabsf(b.y - cy) < lim) { c.on = b.on = false; score += 15; events |= PICK; hit = true; break; }
      }
      if (hit) continue;
      for (auto& e : en) {
        if (!e.on || e.s == DEAD || e.up < 0.25f || e.z < oz || e.z > b.z) continue;
        float k = (e.z - oz) / (b.z - oz + 1e-4f), hx = b.x - b.vx * dt * (1 - k), hy = b.y - b.vy * dt * (1 - k), h = height(e) * e.up;
        if (fabsf(hx - e.x) < (e.k == BIG ? 1.5f : 0.95f) && hy > 0 && hy < h + 0.3f) { b.on = false; hitEnemy(e); break; }
      }
      if (b.z > 45 || b.y < 0) b.on = false;
    }
  }

  // 敵人的雪球現在的位置
  static void where(const Ball& b, float& x, float& y, float& z) {
    if (!b.enemy) { x = b.x; y = b.y; z = b.z; return; }
    float k = clampf(b.t / b.T, 0, 1);
    x = b.x * (1 - k); z = b.z * (1 - k) + 0.6f; y = b.y * (1 - k) + EYE * k + 2.2f * 4 * k * (1 - k) * 0.5f;
  }

  int json(char* s, int n) const override {
    JsonOut j(s, n);
    j.add("{\"ax\":%.3f,\"ay\":%.3f,\"hp\":%d,\"w\":%d,\"cb\":%d,\"hu\":%d,\"e\":[", ax, ay, hp, wave, combo, hurtT > 0);
    bool c = false;
    for (auto& e : en) if (e.on) { j.add("%s[%d,%d,%d,%d,%d,%d,%d]", c ? "," : "", e.id, e.k, e.s, (int)(e.x * 100), (int)(e.z * 100), (int)(clampf(e.up, 0, 1) * 100), e.flash > 0); c = true; }
    j.add("],\"b\":["); c = false;
    for (auto& b : ba) if (b.on) { float x, y, z; where(b, x, y, z); j.add("%s[%d,%d,%d,%d,%d]", c ? "," : "", b.id, b.enemy, (int)(x * 100), (int)(y * 100), (int)(z * 100)); c = true; }
    j.add("]}");
    return j.done();
  }

  void draw(lgfx::LGFXBase& g) override {
    int pan = ax * 10;
    g.fillRect(0, 0, SW, 104, rgb(145, 218, 255)); g.fillRect(0, 104, SW, 136, rgb(255, 255, 255));
    for (int i = 0; i < 6; i++) g.fillCircle(i * 70 - 10 - pan, 128, 46, rgb(218, 255, 255));
    for (int i = 0; i < 9; i++) { int x = i * 42 + (i * 37) % 23 - pan, y = 100 + (i * 13) % 9; g.fillTriangle(x - 10, y, x + 10, y, x, y - 34, rgb(0, 110, 85)); g.fillTriangle(x - 5, y - 18, x + 5, y - 18, x, y - 34, 0xFFFF); }
    g.fillRect(0, 112, SW, 128, 0xFFFF);
    for (int row = 2; row >= 0; row--) {                // 從遠畫到近
      for (auto& e : en) if (e.on && rowOf(e.z) == row) drawEnemy(g, e, pan);
      for (int i = 0; i < NSLOT; i++) {
        float x, z; slotPos(i, x, z); if (rowOf(z) != row) continue;
        float sx, sy, s; proj(x, 0, z - 0.8f, sx, sy, s); sx -= pan;
        g.fillEllipse(sx, sy + 0.2f * s, 1.9f * s, 0.95f * s, rgb(182, 218, 255)); g.fillEllipse(sx, sy + 0.05f * s, 1.8f * s, 0.8f * s, rgb(218, 255, 255));
        g.fillRect(sx - 2 * s, sy + 0.4f * s, 4 * s, 0.9f * s, 0xFFFF);
      }
    }
    for (auto& b : ba) if (b.on) {
      float x, y, z, sx, sy, s; where(b, x, y, z); proj(x, y, z < 0.8f ? 0.8f : z, sx, sy, s); sx -= pan;
      if (!b.enemy) { float o = 1 - clampf(b.z / 7, 0, 1); sx += 60 * o; sy += 70 * o; }
      int r = clampf(0.28f * s, 2, 40);
      g.fillCircle(sx, sy, r + 1, b.enemy ? rgb(255, 0, 0) : rgb(72, 110, 170)); g.fillCircle(sx, sy, r, 0xFFFF);
    }
    int cx = 160 + ax * AX * F - pan, cy = 120 + ay * AY * F;
    uint16_t red = rgb(255, 0, 0);
    g.drawCircle(cx, cy, 13, red); g.drawCircle(cx, cy, 12, red); g.drawFastHLine(cx - 18, cy, 37, red); g.drawFastVLine(cx, cy - 18, 37, red);
    if (hurtT > 0) for (int i = 0; i < 9; i++) g.fillCircle((i * 83) % 320, (i * 57) % 240, 18 + (i * 7) % 18, rgb(218, 255, 255));
    g.fillRect(0, 0, SW, 24, rgb(0, 36, 85));
    for (int i = 0; i < MAX_HP; i++) heart(g, 12 + i * 16, 11, i < hp ? rgb(255, 0, 0) : rgb(72, 72, 85));
    char b[16]; snprintf(b, sizeof(b), "WAVE %d", wave); label(g, b, 140, 12, 1, 0xFFFF);
    if (combo > 1) { snprintf(b, sizeof(b), "x%d", combo > 5 ? 5 : combo); label(g, b, 195, 12, 2, rgb(255, 218, 0)); }
    topScore(g, score);
  }

 private:
  static constexpr float F = 250;
  Enemy en[MAXE]; Ball ba[MAXB];
  int level = 1, hp = 5, wave = 1, kills = 0, combo = 0; uint8_t ids = 0;
  float ax = 0, ay = 0, t = 0, spawnT = 0, coolT = 0, hurtT = 0;

  static int rowOf(float z) { return z < 12 ? 0 : z < 18 ? 1 : 2; }
  static float height(const Enemy& e) { return e.k == BIG ? 3.9f : e.k == GOLD ? 2.4f : 2.8f; }
  static void aimAt(float x, float y, float z, float& a, float& b) { a = x / z / AX; b = -(y - EYE) / z / AY; }
  static void proj(float x, float y, float z, float& sx, float& sy, float& s) { s = F / z; sx = 160 + x * s; sy = 120 - (y - EYE) * s; }

  const Enemy* nearest(float lim) const {
    const Enemy* r = nullptr; float bd = lim * lim;
    for (auto& e : en) if (e.on && e.s != DEAD && e.up > 0.35f) {
      float x, y; aimAt(e.x, height(e) * e.up * 0.6f, e.z, x, y);
      float d = (x - ax) * (x - ax) + (y - ay) * (y - ay) * 0.4f;
      if (d < bd) { bd = d; r = &e; }
    }
    return r;
  }
  void spawnEnemy(float stay) {
    bool used[NSLOT] = {false}; int freeN = 0;
    for (auto& e : en) if (e.on && e.k != GOLD) used[e.slot] = true;
    for (int i = 0; i < NSLOT; i++) freeN += !used[i];
    if (!freeN) return;
    int r = rndi(freeN), sl = 0; for (int i = 0; i < NSLOT; i++) if (!used[i] && r-- == 0) sl = i;
    for (auto& e : en) if (!e.on) {
      e = Enemy(); e.on = true; e.id = ++ids; e.slot = sl; slotPos(sl, e.x, e.z);
      int q = rndi(100);
      e.k = q < 6 ? GOLD : q < 6 + (wave > 1 ? 12 + wave * 2 : 0) ? HELMET : q < 6 + (wave > 2 ? 24 + wave * 3 : 0) ? BIG : MAN;
      e.hp = e.k == HELMET ? 2 : e.k == BIG ? 4 : 1;
      e.stay = stay * rnd(0.85f, 1.25f) * (e.k == BIG ? 1.8f : 1) * (1.1f - clampf(wave * 0.03f, 0, 0.4f));
      if (e.k == GOLD) { e.x = sl & 1 ? 10 : -10; e.stay = 9; }
      return;
    }
  }
  void throwAt(const Enemy& e) {
    for (auto& b : ba) if (!b.on) {
      b = Ball(); b.on = b.enemy = true; b.id = ++ids; b.x = e.x; b.y = height(e) * 0.8f; b.z = e.z; b.T = (level == 0 ? 2.2f : level == 1 ? 1.6f : 1.2f);
      return;
    }
  }
  void hitEnemy(Enemy& e) {
    e.hp -= 1; e.flash = 0.12f;
    if (e.hp > 0) { events |= HIT; return; }
    static const int P[] = {20, 40, 80, 100};
    combo++; score += P[e.k] * (combo > 5 ? 5 : combo); e.s = DEAD; e.up = fminf(e.up, 1);
    events |= e.k == BIG ? BIGKILL : KILL;
    if (e.k == GOLD) { if (hp < MAX_HP) hp++; events |= POWER; }
    if (++kills >= 8 + wave * 2) { kills = 0; wave++; events |= LEVEL; }
  }
  void drawEnemy(lgfx::LGFXBase& g, const Enemy& e, int pan) const {
    float sx, sy, s; float h = height(e); proj(e.x, h * (e.up - 1), e.z, sx, sy, s); sx -= pan;
    float u = s * h / 2.8f;
    uint16_t body = e.flash > 0 ? rgb(255, 145, 85) : e.k == GOLD ? rgb(255, 182, 0) : 0xFFFF, line = rgb(110, 145, 170), ink = rgb(0, 0, 0);
    auto ball = [&](float y, float r) { g.fillCircle(sx, sy - y * u, r * u + 1, line); g.fillCircle(sx, sy - y * u, r * u, body); };
    ball(0.6f, 0.75f); ball(1.45f, 0.55f); ball(2.15f, 0.42f);
    g.fillCircle(sx - 0.15f * u, sy - 2.25f * u, 0.06f * u + 1, ink); g.fillCircle(sx + 0.15f * u, sy - 2.25f * u, 0.06f * u + 1, ink);
    g.fillTriangle(sx, sy - 2.2f * u, sx, sy - 2.0f * u, sx + 0.4f * u, sy - 2.08f * u, rgb(255, 110, 0));
    if (e.k == HELMET) g.fillEllipse(sx, sy - 2.45f * u, 0.5f * u, 0.28f * u, rgb(110, 110, 85));
    else if (e.k != GOLD) { g.fillRect(sx - 0.5f * u, sy - 2.55f * u, u, 0.1f * u + 1, ink); g.fillRect(sx - 0.3f * u, sy - 2.95f * u, 0.6f * u, 0.45f * u, e.k == BIG ? rgb(182, 0, 0) : ink); }
    if (e.s == WINDUP) { g.fillCircle(sx, sy - 3.4f * u, 9, rgb(255, 0, 0)); label(g, "!", sx, sy - 3.4f * u, 2, 0xFFFF); g.fillCircle(sx + 0.8f * u, sy - 2.2f * u, 0.25f * u, 0xFFFF); }
  }
};
