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
    const Zone& Z = zoneLook();
    camX = x * 1.35f;
    art::vgrad(0, HOR, Z.skyT, Z.skyB);
    for (int i = 0; i < 12; i++) {                     // 遠方的大樓
      int h = 14 + (i * 53) % 30, bx = i * 30 - 20 - x * 5;
      g.fillRect(bx, HOR - h, 24, h, tone(Z.far, Z.skyB, 0.35f + (i % 3) * 0.15f));
    }
    for (int y0 = HOR; y0 < SH; y0++) {                // 地面，用條紋表現速度
      float z = F * CH / (y0 - HOR + 0.5f) - CZ, s = F / (z + CZ);
      bool alt = (int)floorf((z + dist) / 5) & 1;
      float fog = clampf((z - 30) / 60, 0, 1) * 0.75f, c = 160 - camX * s;
      art::hline(0, y0, SW, tone(alt ? Z.groundA : Z.groundB, Z.skyB, fog));
      art::span(y0, c - 4.3f * s, c + 4.3f * s, tone(Z.walk, Z.skyB, fog));
      art::span(y0, c - 3.3f * s, c + 3.3f * s, tone(alt ? Z.roadA : Z.roadB, Z.skyB, fog));
      uint16_t ln = tone(Z.line, Z.skyB, fog);
      for (int k = -1; k <= 1; k += 2) {
        art::span(y0, c + (k * 3.3f - 0.08f) * s, c + (k * 3.3f + 0.08f) * s, ln);
        if (alt) art::span(y0, c + (k * 1.1f - 0.05f) * s, c + (k * 1.1f + 0.05f) * s, ln);
      }
    }
    art::Fx sfx; sfx.tint = Z.tint; sfx.amount = Z.amount;
    for (int k = 6; k >= 0; k--) for (int sd = -1; sd <= 1; sd += 2) {    // 路邊的房子和樹：從遠畫到近
      float base = floorf(dist / 14) + k, z = base * 14 - dist, sx, sy, s;
      uint32_t h = ((uint32_t)base * 2 + (sd > 0)) * 2654435761u >> 12;
      sfx.mirror = sd > 0;
      if (z > 1.5f) { proj(sd * 5.6f, 0, z, sx, sy, s); art::at(SPR_HOUSE0 + h % 3, sx, sy, s, sfx); }
      if (z - 7 > -3) { proj(sd * 4.0f, 0, z - 7, sx, sy, s); art::at(h & 8 ? SPR_TREE : SPR_LAMP, sx, sy, s, sfx); }
    }
    uint8_t ord[MAXO]; int n = 0;
    for (int i = 0; i < MAXO; i++) if (ob[i].on && ob[i].z > -3) { int k = n++; while (k > 0 && ob[ord[k - 1]].z < ob[i].z) { ord[k] = ord[k - 1]; k--; } ord[k] = i; }
    bool me = false;
    for (int i = 0; i < n; i++) { const Obj& o = ob[ord[i]]; if (o.z < 0 && !me) { drawMe(g); me = true; } drawObj(g, o); }
    if (!me) drawMe(g);
    for (int i = 0; i < maxHp(); i++) heart(g, 12 + i * 16, 11, i < hp ? rgb(255, 60, 60) : rgb(60, 66, 96));
    char b[16]; snprintf(b, sizeof(b), "%dm", (int)dist); labelS(g, b, 160, 12, 2, 0xFFFF);
    if (shield) art::put(SPR_SHIELD, 78, 12, 0.4f);
    if (magnet > 0) art::put(SPR_MAGNET, 100, 12, 0.4f);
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
  // 每 4 個區域換一次顏色：白天、黃昏、夜晚、雪地
  struct Zone { uint8_t skyT[3], skyB[3], far[3], groundA[3], groundB[3], walk[3], roadA[3], roadB[3], line[3]; uint16_t tint; int amount; };
  const Zone& zoneLook() const {
    static const Zone Z[4] = {
      {{80, 170, 245}, {200, 232, 252}, {120, 140, 180}, {88, 172, 76}, {78, 158, 68}, {186, 186, 178}, {92, 94, 104}, {84, 86, 96}, {245, 245, 245}, 0xFFFF, 0},
      {{235, 120, 80}, {255, 212, 140}, {150, 90, 100}, {210, 150, 90}, {196, 138, 82}, {206, 180, 150}, {106, 92, 96}, {98, 84, 88}, {255, 236, 200}, rgb(255, 150, 70), 50},
      {{8, 10, 36}, {40, 44, 104}, {30, 34, 80}, {16, 44, 54}, {12, 36, 46}, {58, 62, 92}, {40, 42, 62}, {34, 36, 56}, {190, 200, 240}, rgb(6, 10, 40), 120},
      {{140, 180, 240}, {226, 236, 252}, {160, 176, 210}, {246, 248, 252}, {230, 236, 246}, {206, 214, 228}, {120, 130, 150}, {112, 122, 142}, {250, 250, 250}, 0xFFFF, 40},
    };
    return Z[zone % 4];
  }
  void drawObj(lgfx::LGFXBase& g, const Obj& o) const {
    const Zone& Z = zoneLook();
    float l = o.lane * 2.2f, sx, sy, s;
    art::Fx fx; fx.tint = Z.tint; fx.amount = Z.amount;
    if (o.z > 45) { fx.tint = rgb(Z.skyB[0], Z.skyB[1], Z.skyB[2]); fx.amount = (int)(clampf((o.z - 45) / 50, 0, 1) * 180); }
    switch (o.k) {
      case HURDLE: proj(l, 0, o.z, sx, sy, s); art::at(SPR_HURDLE, sx, sy, s, fx); break;
      case HIGH_BAR: proj(l, 0, o.z, sx, sy, s); art::at(SPR_BAR, sx, sy, s, fx); break;
      case BLOCK: {                                    // 公車。不在正前方時，畫看得到側面的圖片
        proj(l, 0, o.z - 2.2f, sx, sy, s);
        float off = l - camX;
        fx.mirror = off > 0;
        art::at(SPR_BUS0_0 + (o.id % 3) * 2 + (fabsf(off) > 1.2f), sx, sy, fminf(s, 70), fx); break;
      }
      case COIN: {
        float cx = l; if (magnet > 0 && o.z < 12) cx += (x * 2.2f - l) * (1 - clampf(o.z / 12, 0, 1));
        proj(cx, o.y, o.z, sx, sy, s); art::at(SPR_COIN_0 + (((int)(t * 9) + o.id) & 3), sx, sy, s, fx); break;
      }
      default: proj(l, o.y, o.z, sx, sy, s); art::at(o.k == SHIELD ? SPR_SHIELD : SPR_MAGNET, sx, sy, s, fx); break;
    }
  }
  void drawMe(lgfx::LGFXBase& g) const {
    float sx, sy, s, gx, gy; proj(x * 2.2f, 0, 0, gx, gy, s);
    art::panel(gx - 0.5f * s, gy - 0.12f * s, s, 0.26f * s, 0.13f * s, 0, 90);   // 影子
    if (inv > 0 && ((int)(t * 16) & 1)) return;
    proj(x * 2.2f, y, 0, sx, sy, s);
    int id = slide > 0 ? SPR_SLIDE : y > 0.05f ? SPR_JUMP : SPR_RUN_0 + (int)(dist * 1.5f) % 6;
    art::at(id, sx, sy + 0.17f * s, s);
    if (shield) art::ring(sx, sy - 0.8f * s, 1.15f * s, 2.5f, rgb(60, 210, 255), 220);
  }
};
