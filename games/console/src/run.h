// ============================================================
//  跑酷：3 條跑道，沒有終點。左右換道、跳、滑，越跑越快
//  座標：x 是跑道（-1、0、1），z 是到玩家的距離
// ============================================================
#pragma once
#include "gfx.h"

class RunGame : public Game {
 public:
  enum Kind : uint8_t { HURDLE, HIGH_BAR, BLOCK, COIN, SHIELD, MAGNET };
  struct Obj { bool on; Kind k; uint8_t id; int8_t lane; float z, y; };
  static const int MAXO = 64;
  static constexpr float GRAV = 30, JUMPV = 10.6f, VIEW = 95;

  void begin(int lv) override {
    level = lv; events = score = 0; over = false;
    for (auto& o : ob) o.on = false;
    lane = safe = 0; x = y = vy = 0; slide = 0; dist = 0; nextRow = 45; hp = maxHp(); inv = 0; magnet = 0; shield = false; coins = 0; stumble = 0; buf = F_NONE; bufT = 0; zone = 0; t = 0; frac = 0;
  }
  int maxHp() const { return level == 0 ? 3 : level == 1 ? 2 : 1; }
  int life() const override { return hp * 100 / maxHp(); }
  float speed() const {
    static const float A[] = {11, 14, 17}, B[] = {22, 28, 34};
    return (A[level] + (B[level] - A[level]) * (1 - expf(-dist / 1400))) * (stumble > 0 ? 0.55f : 1);
  }

  void update(const Pad& in, float dt) override {
    if (over) return;
    t += dt; if (inv > 0) inv -= dt; if (magnet > 0) magnet -= dt; if (stumble > 0) stumble -= dt; if (slide > 0) slide -= dt;
    float V = speed(), step = V * dt;
    dist += step; frac += step; while (frac >= 1) { frac -= 1; score++; }
    int zn = (int)(dist / 500);
    if (zn != zone) { zone = zn; events |= LEVEL; }

    // ---- 動作 ----
    Flick f = in.flick; if (f == F_NONE && in.tap) f = F_UP;
    if (f == F_LEFT && lane > -1) { lane--; events |= MOVE; }
    if (f == F_RIGHT && lane < 1) { lane++; events |= MOVE; }
    if (f == F_UP || f == F_DOWN) { buf = f; bufT = 0.22f; }     // 太早按也有效
    if (bufT > 0) {
      bufT -= dt;
      bool ground = y <= 0 && vy <= 0;
      if (buf == F_UP && ground) { vy = JUMPV; slide = 0; bufT = 0; events |= JUMP; }
      else if (buf == F_DOWN) { if (!ground) vy = -16; else { slide = 0.62f; bufT = 0; events |= SLIDE; } }
    }
    if (y > 0 || vy > 0) { y += vy * dt; vy -= GRAV * dt; if (y <= 0) { y = 0; vy = 0; } }
    x += (lane - x) * ease(15, dt);

    // ---- 產生 ----
    nextRow -= step;
    while (nextRow < VIEW) row(nextRow, V);

    // ---- 碰撞 ----
    for (auto& o : ob) {
      if (!o.on) continue;
      float oz = o.z; o.z -= step;
      if (o.z < -6) { o.on = false; continue; }
      if (o.k >= COIN) {
        bool pull = o.k == COIN && magnet > 0 && o.z < 12;
        if ((o.z < 0.9f && oz > -0.9f && fabsf(o.lane - x) < 0.55f && fabsf(o.y - y - 0.8f) < 1.3f) || (pull && o.z < 1.5f)) {
          o.on = false;
          if (o.k == COIN) { coins++; score += 5; events |= PICK; }
          else { if (o.k == SHIELD) shield = true; else magnet = 9; events |= POWER; }
        }
        continue;
      }
      if (inv > 0 || fabsf(o.lane - x) > 0.62f) continue;
      float half = o.k == BLOCK ? 2.2f : 0.45f;
      if (o.z - half > 0.3f || o.z + half < -0.1f) continue;
      bool ok = o.k == HURDLE ? y > 0.75f : o.k == HIGH_BAR ? slide > 0 : false;
      if (ok) continue;
      inv = 1.5f;
      if (shield) { shield = false; events |= HIT; continue; }
      hp--; stumble = 0.8f; events |= HURT;
      if (hp <= 0) { over = true; events |= OVER; return; }
    }
  }

  int json(char* b, int n) const override {
    JsonOut j(b, n);
    j.add("{\"x\":%.2f,\"y\":%.2f,\"sl\":%d,\"d\":%.1f,\"V\":%.1f,\"hp\":%d,\"mh\":%d,\"c\":%d,\"sh\":%d,\"mg\":%d,\"iv\":%d,\"zn\":%d,\"o\":[",
          x, y, slide > 0, dist, speed(), hp, maxHp(), coins, shield, magnet > 0, inv > 0, zone);
    bool c = false;
    for (auto& o : ob) if (o.on) { j.add("%s[%d,%d,%d,%d,%d]", c ? "," : "", o.id, o.k, o.lane, (int)(o.z * 10), (int)(o.y * 10)); c = true; }
    j.add("]}");
    return j.done();
  }

  void draw(lgfx::LGFXBase& g) override {
    static const uint8_t SKY[4][3] = {{110, 218, 255}, {255, 145, 85}, {36, 36, 85}, {182, 218, 255}}, GND[4][3] = {{0, 145, 0}, {218, 145, 85}, {0, 36, 85}, {255, 255, 255}};
    int zi = zone % 4;
    camX = x * 1.35f;
    g.fillRect(0, 0, SW, HOR, rgb(SKY[zi][0], SKY[zi][1], SKY[zi][2]));
    for (int i = 0; i < 9; i++) { int h = 20 + (i * 53) % 34, bx = i * 40 - 12 - x * 6; g.fillRect(bx, HOR - h, 30, h, zi == 2 ? rgb(72, 72, 170) : rgb(145, 145, 170)); }
    uint16_t gr = rgb(GND[zi][0], GND[zi][1], GND[zi][2]);
    for (int y0 = HOR; y0 < SH; y0++) {                // 地面，用條紋表現速度
      float z = F * CH / (y0 - HOR + 0.5f) - CZ, s = F / (z + CZ);
      bool alt = (int)floorf((z + dist) / 5) & 1;
      g.drawFastHLine(0, y0, SW, gr);
      if (alt) { g.drawFastHLine(0, y0, SW, zi == 3 ? rgb(218, 255, 255) : zi == 0 ? rgb(0, 110, 0) : zi == 1 ? rgb(182, 110, 85) : rgb(0, 0, 85)); }
      int l = 160 + (-3.3f - camX) * s, r = 160 + (3.3f - camX) * s;
      g.drawFastHLine(l, y0, r - l, alt ? rgb(110, 110, 85) : rgb(72, 72, 85));
      for (int k = -1; k <= 1; k += 2) g.drawFastHLine(160 + (k * 1.1f - camX) * s, y0, (int)(0.08f * s) + 1, 0xFFFF);
    }
    uint8_t ord[MAXO]; int n = 0;
    for (int i = 0; i < MAXO; i++) if (ob[i].on && ob[i].z > -3) { int k = n++; while (k > 0 && ob[ord[k - 1]].z < ob[i].z) { ord[k] = ord[k - 1]; k--; } ord[k] = i; }
    bool me = false;
    for (int i = 0; i < n; i++) { const Obj& o = ob[ord[i]]; if (o.z < 0 && !me) { drawMe(g); me = true; } drawObj(g, o); }
    if (!me) drawMe(g);
    for (int i = 0; i < maxHp(); i++) heart(g, 12 + i * 16, 10, i < hp ? rgb(255, 0, 0) : rgb(72, 72, 85));
    char b[16]; snprintf(b, sizeof(b), "%dm", (int)dist); label(g, b, 160, 11, 2, 0xFFFF);
    if (shield) g.drawCircle(76, 10, 7, rgb(0, 218, 255));
    if (magnet > 0) label(g, "MAGNET", 105, 10, 1, rgb(255, 0, 0));
    topScore(g, score);
  }

 private:
  static constexpr float F = 210, CH = 3.6f, CZ = 5.5f; static const int HOR = 84;
  Obj ob[MAXO];
  int level = 1, lane = 0, safe = 0, hp = 1, coins = 0, zone = 0; uint8_t ids = 0;
  float x = 0, y = 0, vy = 0, slide = 0, dist = 0, nextRow = 0, inv = 0, magnet = 0, stumble = 0, bufT = 0, t = 0, frac = 0, camX = 0;
  bool shield = false; Flick buf = F_NONE;

  void add(Kind k, int l, float z, float yy) {
    for (auto& o : ob) if (!o.on) { o.on = true; o.k = k; o.id = ++ids; o.lane = l; o.z = z; o.y = yy; return; }
  }
  // 產生一排障礙。safe 是一定可以通過的跑道，每次最多移動 1 條。
  void row(float z, float V) {
    int prev = safe;
    safe += rndi(3) - 1; if (safe < -1) safe = -1; if (safe > 1) safe = 1;
    int hard = clampf(dist / 300, 0, 5) + level;
    Kind sk = COIN; int q = rndi(100);
    if (q < 18 + hard * 5) sk = HURDLE; else if (q < 30 + hard * 8) sk = HIGH_BAR;
    for (int l = -1; l <= 1; l++) {
      if (l == safe) { if (sk != COIN) add(sk, l, z, 0); continue; }
      int r = rndi(100);
      if (r < 38 + hard * 5) add(BLOCK, l, z + 1.8f, 0); else if (r < 62 + hard * 3) add(rndi(2) ? HURDLE : HIGH_BAR, l, z, 0);
    }
    int c = rndi(100);
    if (c < 5) add(rndi(2) ? SHIELD : MAGNET, safe, z + 6, 0.9f);
    else if (c < 70) for (int i = 0; i < 4; i++) add(COIN, sk == HURDLE ? safe : (i < 1 && prev != safe ? prev : safe), z + (sk == HURDLE ? -2.4f + i * 1.6f : 4 + i * 1.8f), sk == HURDLE ? (i == 0 || i == 3 ? 1.3f : 2.2f) : 0.8f);
    static const float GAP[] = {1.35f, 1.1f, 0.95f};
    nextRow += clampf(V * GAP[level] * rnd(0.95f, 1.35f), 13, 60);
  }
  void proj(float ox, float oy, float oz, float& sx, float& sy, float& s) const { s = F / (oz + CZ); sx = 160 + (ox - camX) * s; sy = HOR + (CH - oy) * s; }
  void slab(lgfx::LGFXBase& g, float l, float y0, float y1, float w, float z, float dep, uint16_t c, uint16_t top) const {
    float ax, ay, as, bx, by, bs; proj(l, y1, z, ax, ay, as); proj(l, y1, z + dep, bx, by, bs);
    if (by < ay) { g.fillTriangle(ax - w * as, ay, ax + w * as, ay, bx + w * bs, by, top); g.fillTriangle(ax - w * as, ay, bx + w * bs, by, bx - w * bs, by, top); }
    g.fillRect(ax - w * as, ay, 2 * w * as, (y1 - y0) * as + 1, c);
  }
  void drawObj(lgfx::LGFXBase& g, const Obj& o) const {
    float l = o.lane * 2.2f, sx, sy, s;
    switch (o.k) {
      case HURDLE: slab(g, l, 0, 0.85f, 1.0f, o.z - 0.3f, 0.6f, rgb(255, 72, 0), rgb(255, 182, 85)); proj(l, 0.5f, o.z - 0.3f, sx, sy, s); g.fillRect(sx - s, sy - 0.1f * s, 2 * s, 0.22f * s, 0xFFFF); break;
      case HIGH_BAR:
        slab(g, l - 0.95f, 0, 2.6f, 0.08f, o.z, 0.2f, rgb(145, 145, 170), 0xFFFF); slab(g, l + 0.95f, 0, 2.6f, 0.08f, o.z, 0.2f, rgb(145, 145, 170), 0xFFFF);
        slab(g, l, 1.15f, 2.4f, 1.0f, o.z, 0.3f, rgb(255, 218, 0), rgb(255, 255, 170)); proj(l, 1.8f, o.z, sx, sy, s); g.fillTriangle(sx - 0.4f * s, sy - 0.25f * s, sx + 0.4f * s, sy - 0.25f * s, sx, sy + 0.4f * s, 0); break;
      case BLOCK: slab(g, l, 0, 2.9f, 1.02f, o.z - 2.2f, 4.4f, rgb(0, 72, 170), rgb(110, 182, 255)); proj(l, 2.1f, o.z - 2.2f, sx, sy, s); g.fillRect(sx - 0.7f * s, sy - 0.4f * s, 1.4f * s, 0.8f * s, rgb(182, 218, 255)); break;
      case COIN: { float cx = l; if (magnet > 0 && o.z < 12) cx += (x * 2.2f - l) * (1 - clampf(o.z / 12, 0, 1)); proj(cx, o.y, o.z, sx, sy, s); g.fillCircle(sx, sy, 0.3f * s + 1, rgb(255, 182, 0)); g.fillCircle(sx, sy, 0.17f * s, rgb(255, 255, 85)); break; }
      default: proj(l, o.y, o.z, sx, sy, s); g.fillCircle(sx, sy, 0.5f * s + 1, o.k == SHIELD ? rgb(0, 182, 255) : rgb(255, 0, 85)); label(g, o.k == SHIELD ? "S" : "M", sx, sy, clampf(s / 16, 1, 4), 0xFFFF); break;
    }
  }
  void drawMe(lgfx::LGFXBase& g) const {
    float sx, sy, s, gx, gy; proj(x * 2.2f, 0, 0, gx, gy, s); g.fillEllipse(gx, gy, 0.5f * s, 0.13f * s, rgb(36, 36, 0));
    if (inv > 0 && ((int)(t * 16) & 1)) return;
    proj(x * 2.2f, y, 0, sx, sy, s);
    uint16_t shirt = rgb(255, 36, 85), skin = rgb(255, 182, 170), pant = rgb(0, 36, 170), hair = rgb(72, 36, 0);
    if (slide > 0) { g.fillRoundRect(sx - 0.45f * s, sy - 0.55f * s, 0.9f * s, 0.5f * s, 5, shirt); g.fillCircle(sx, sy - 0.6f * s, 0.23f * s, hair); }
    else {
      float a = y > 0 ? 0.8f : sinf(dist * 1.6f);
      g.fillRect(sx - 0.28f * s, sy - 0.65f * s, 0.22f * s, (0.62f - 0.22f * (a > 0 ? a : 0)) * s, pant); g.fillRect(sx + 0.06f * s, sy - 0.65f * s, 0.22f * s, (0.62f - 0.22f * (a < 0 ? -a : 0)) * s, pant);
      g.fillRoundRect(sx - 0.34f * s, sy - 1.35f * s, 0.68f * s, 0.75f * s, 4, shirt);
      g.fillCircle(sx - 0.43f * s, sy - (1.0f + 0.15f * a) * s, 0.12f * s, skin); g.fillCircle(sx + 0.43f * s, sy - (1.0f - 0.15f * a) * s, 0.12f * s, skin);
      g.fillCircle(sx, sy - 1.62f * s, 0.27f * s, hair); g.fillRect(sx - 0.26f * s, sy - 1.6f * s, 0.52f * s, 0.1f * s, rgb(255, 218, 0));
    }
    if (shield) { g.drawCircle(sx, sy - 0.8f * s, 1.15f * s, rgb(0, 218, 255)); g.drawCircle(sx, sy - 0.8f * s, 1.15f * s + 1, rgb(0, 218, 255)); }
  }
};
