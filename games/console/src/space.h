// ============================================================
//  太空射擊：飛過隕石帶，打敵機和母艦
//  座標：x 向右，y 向上，z 向前。太空船在 z = 0
// ============================================================
#pragma once
#include "gfx.h"

class SpaceGame : public Game {
 public:
  enum Kind : uint8_t { ROCK, BIGROCK, GEM, FIGHTER, SHOT, STAR, MOTHER };
  struct Obj { bool on; Kind k; uint8_t id; float x, y, z, vx, vy, vz, r, hp, t, flash; };
  struct Laser { bool on; float x, y, z; };
  static const int MAXO = 30, MAXL = 14;
  static constexpr float FX = 10, FY = 6;           // 可以飛的範圍

  void begin(int lv) override {
    level = lv; events = score = 0; over = false;
    for (auto& o : ob) o.on = false;
    for (auto& l : la) l.on = false;
    x = y = vx = vy = 0; shield = 100; t = 0; spawnT = 1; fireT = 0; triple = 0; sector = 1; inv = 0; dist = 0; motherT = 45;
  }
  int life() const override { return (int)ceilf(shield); }
  float speed() const { return (level == 0 ? 26 : level == 1 ? 33 : 40) + (sector - 1) * 4.5f; }

  void update(const Pad& in, float dt) override {
    if (over) return;
    t += dt;
    if (inv > 0) inv -= dt;
    if (triple > 0) triple -= dt;
    float V = speed();
    dist += V * dt;
    pts += dt * 10; if (pts >= 1) { score += (int)pts; pts -= (int)pts; }
    int s = 1 + (int)(t / 28);
    if (s > sector) { sector = s > 12 ? 12 : s; if (s <= 12) events |= LEVEL; }

    vx += (in.x * 17 - vx) * ease(9, dt); vy += (-in.y * 13 - vy) * ease(9, dt);
    x = clampf(x + vx * dt, -FX, FX); y = clampf(y + vy * dt, -FY, FY);

    fireT -= dt;
    if (in.fire && fireT <= 0) {
      fireT = 0.17f;
      laser(x, y);
      if (triple > 0) { laser(x - 1.6f, y); laser(x + 1.6f, y); }
      events |= SHOOT;
    }
    for (auto& l : la) if (l.on) { l.z += 150 * dt; if (l.z > 115) l.on = false; }

    // ---- 出現 ----
    motherT -= dt;
    bool mother = false;
    for (auto& o : ob) mother |= o.on && o.k == MOTHER;
    if (motherT <= 0 && !mother) { spawn(MOTHER, 0, 2, 115); motherT = 60; mother = true; events |= BOSS; }
    spawnT -= dt;
    if (spawnT <= 0) {
      static const float GAP[] = {0.75f, 0.46f, 0.32f};
      spawnT = GAP[level] * rnd(0.6f, 1.3f) / (1 + 0.10f * (sector - 1)) * (mother ? 2.0f : 1.0f);
      int r = rndi(100);
      Kind k = r < 6 ? GEM : r < 9 ? STAR : r < 9 + (sector > 1 ? 14 + sector : 0) ? FIGHTER : r < 60 ? ROCK : BIGROCK;
      float ax = rndi(100) < 45 ? x + rnd(-3, 3) : rnd(-FX, FX), ay = rndi(100) < 45 ? y + rnd(-2, 2) : rnd(-FY, FY);
      spawn(k, clampf(ax, -FX, FX), clampf(ay, -FY, FY), 110);
    }

    // ---- 移動和碰撞 ----
    static const float DMG[] = {10, 20, 30}, AIM[] = {1.3f, 0.8f, 0.45f};
    for (auto& o : ob) {
      if (!o.on) continue;
      o.t += dt; if (o.flash > 0) o.flash -= dt;
      float oz = o.z;
      o.x += o.vx * dt; o.y += o.vy * dt;
      if (o.k == MOTHER) {
        if (o.z > 48) o.z -= V * 1.2f * dt; else { o.z = 48; oz = 48; }
        o.x = sinf(o.t * 0.7f) * 6; o.y = 1.5f + sinf(o.t * 1.1f) * 2.5f;
        shootT -= dt;
        if (o.z <= 48 && shootT <= 0) { shootT = level == 0 ? 1.5f : level == 1 ? 1.0f : 0.7f; enemyShot(o.x - 3, o.y); enemyShot(o.x + 3, o.y); }
        if (o.t > 40) { o.on = false; continue; }      // 打不倒時會離開
      } else if (o.k == FIGHTER) {
        o.z -= V * 0.8f * dt;
        o.x += cosf(o.t * 2.2f + o.id) * 5 * dt;
        if (o.vz > 0 && o.z < 70) { o.vz -= dt; if (o.vz <= 0) { enemyShot(o.x, o.y); if (level == 2) o.vz = 0.9f; } }
      } else if (o.k == SHOT) o.z -= 55 * dt;
      else {
        o.z -= V * dt;
        if (o.k == GEM || o.k == STAR) if (o.z < 45) { o.x += (x - o.x) * 0.8f * dt; o.y += (y - o.y) * 0.8f * dt; }
      }
      if (o.k != GEM && o.k != STAR) for (auto& l : la) {
        if (!l.on) continue;
        float dz = l.z - o.z, reach = o.r + 150 * dt;
        if (fabsf(dz) > reach) continue;
        float dx = l.x - o.x, dy = l.y - o.y, r = o.r + AIM[level];
        if (dx * dx + dy * dy < r * r) { l.on = false; damage(o); if (!o.on) break; }
      }
      if (!o.on) continue;
      if (o.k != MOTHER && oz >= 0 && o.z < o.r) {
        float dx = x - o.x, dy = y - o.y, pick = o.k == GEM || o.k == STAR, r = o.r + (pick ? 2.2f : 0.55f);
        if (dx * dx + dy * dy < r * r) {
          if (o.k == GEM) { shield = fminf(100, shield + 15); score += 50; events |= PICK; o.on = false; }
          else if (o.k == STAR) { triple = 10; score += 50; events |= POWER; o.on = false; }
          else if (inv <= 0) {
            shield -= o.k == SHOT ? DMG[level] * 0.7f : DMG[level]; inv = 0.9f; events |= HURT; o.on = false;
            if (shield <= 0) { shield = 0; over = true; events |= OVER; return; }
          }
        }
      }
      if (o.z < -8) o.on = false;
    }
  }

  int json(char* b, int n) const override {
    JsonOut j(b, n);
    j.add("{\"x\":%.2f,\"y\":%.2f,\"vx\":%.1f,\"vy\":%.1f,\"V\":%.0f,\"sec\":%d,\"tr\":%d,\"iv\":%d,\"o\":[", x, y, vx, vy, speed(), sector, triple > 0, inv > 0);
    bool c = false;
    for (auto& o : ob) if (o.on) { j.add("%s[%d,%d,%d,%d,%d,%d]", c ? "," : "", o.id, o.k, (int)(o.x * 10), (int)(o.y * 10), (int)(o.z * 10), o.flash > 0);
      if (o.k == MOTHER && j.ok) { j.len--; j.add(",%d]", (int)(o.hp * 100 / motherHp())); } c = true; }
    j.add("],\"l\":[");
    c = false;
    for (int i = 0; i < MAXL; i++) if (la[i].on) { j.add("%s[%d,%d,%d,%d]", c ? "," : "", i, (int)(la[i].x * 10), (int)(la[i].y * 10), (int)(la[i].z * 10)); c = true; }
    j.add("]}");
    return j.done();
  }

  void draw(lgfx::LGFXBase& g) override {
    g.fillScreen(0);
    camX = x * 0.62f; camY = y * 0.62f + 1.4f;
    for (int i = 0; i < 46; i++) {                    // 星星
      uint32_t h = (i + 1) * 2654435761u;
      float z = 110 - fmodf(dist * 0.8f + (h & 127) * 0.87f, 110), sx, sy, s;
      project(((h >> 8) % 100 - 50) * 0.9f, ((h >> 16) % 100 - 50) * 0.6f, z, sx, sy, s);
      int w = z < 30 ? 2 : 1; g.fillRect(sx, sy, w, w + (z < 25), z < 60 ? 0xFFFF : rgb(110, 110, 170));
    }
    uint8_t order[MAXO]; int n = 0;                   // 從遠畫到近
    for (int i = 0; i < MAXO; i++) if (ob[i].on) { int k = n++; while (k > 0 && ob[order[k - 1]].z < ob[i].z) { order[k] = order[k - 1]; k--; } order[k] = i; }
    bool ship = false;
    for (int i = 0; i < n; i++) { const Obj& o = ob[order[i]]; if (o.z < 0 && !ship) { lasers(g); drawShip(g); ship = true; } drawObj(g, o); }
    if (!ship) { lasers(g); drawShip(g); }
    char b[16];
    g.drawRect(6, 7, 104, 12, 0xFFFF);
    g.fillRect(8, 9, shield, 8, shield < 30 ? rgb(255, 72, 0) : rgb(0, 218, 255));
    snprintf(b, sizeof(b), "SECTOR %d", sector); label(g, b, 160, 13, 1, rgb(180, 180, 255));
    topScore(g, score);
    for (auto& o : ob) if (o.on && o.k == MOTHER) { g.drawRect(60, 226, 200, 8, 0xFFFF); g.fillRect(62, 228, 196 * clampf(o.hp / motherHp(), 0, 1), 4, rgb(255, 0, 0)); }
  }

 private:
  Obj ob[MAXO]; Laser la[MAXL];
  int level = 1, sector = 1; uint8_t ids = 0;
  float x = 0, y = 0, vx = 0, vy = 0, shield = 100, t = 0, spawnT = 0, fireT = 0, triple = 0, inv = 0, dist = 0, motherT = 0, shootT = 0, pts = 0;
  float camX = 0, camY = 0;

  float motherHp() const { return 22 + level * 8; }
  void laser(float lx, float ly) { for (auto& l : la) if (!l.on) { l = {true, lx, ly, 2}; return; } }
  Obj* spawn(Kind k, float ox, float oy, float oz) {
    static const float R[] = {1.1f, 2.1f, 1.0f, 1.5f, 0.6f, 1.0f, 5.0f}, H[] = {1, 3, 1, 2, 1, 1, 0};
    for (auto& o : ob) if (!o.on) {
      o = Obj(); o.on = true; o.k = k; o.id = ++ids; o.x = ox; o.y = oy; o.z = oz; o.r = R[k]; o.hp = k == MOTHER ? motherHp() : H[k];
      if (k == ROCK || k == BIGROCK) { o.vx = rnd(-1, 1); o.vy = rnd(-0.7f, 0.7f); }
      if (k == FIGHTER) o.vz = rnd(0.2f, 0.9f);        // 射擊前的時間
      return &o;
    }
    return nullptr;
  }
  void enemyShot(float ox, float oy) {                 // 固定從敵機飛向玩家現在的位置
    float oz = 0; for (auto& o : ob) if (o.on && fabsf(o.x - ox) < 4 && (o.k == FIGHTER || o.k == MOTHER)) oz = o.z;
    if (oz < 12) return;
    Obj* s = spawn(SHOT, ox, oy, oz - 2);
    if (s) { float tt = oz / 55; s->vx = (x - ox) / tt; s->vy = (y - oy) / tt; }
  }
  void damage(Obj& o) {
    o.hp -= 1; o.flash = 0.08f;
    if (o.hp > 0) { events |= HIT; return; }
    static const int P[] = {20, 60, 0, 100, 10, 0, 1000};
    score += P[o.k]; o.on = false;
    events |= o.k == MOTHER || o.k == BIGROCK ? BIGKILL : KILL;
    float ox = o.x, oy = o.y, oz = o.z; Kind k = o.k;
    if (k == BIGROCK && level > 0) for (int s = -1; s <= 1; s += 2) { Obj* p = spawn(ROCK, ox + s, oy, oz); if (p) p->vx = s * 4; }
    if (k == MOTHER) { spawn(GEM, ox - 2, oy, oz); spawn(STAR, ox + 2, oy, oz); motherT = 60; }
  }
  void project(float ox, float oy, float oz, float& sx, float& sy, float& s) const {
    s = 200 / (oz + 9.5f); sx = 160 + (ox - camX) * s; sy = 120 - (oy - camY) * s;
  }
  void lasers(lgfx::LGFXBase& g) const {
    for (auto& l : la) if (l.on) {
      float a, b, c, d, s; project(l.x, l.y, l.z, a, b, s); project(l.x, l.y, l.z + 7, c, d, s);
      g.drawLine(a, b, c, d, rgb(0, 255, 170)); g.drawLine(a + 1, b, c, d, rgb(0, 255, 170));
    }
  }
  void drawShip(lgfx::LGFXBase& g) const {
    if (inv > 0 && ((int)(t * 18) & 1)) return;
    float sx, sy, s; project(x, y, 0, sx, sy, s);
    float b = vx * 0.55f;                              // 轉彎時傾斜
    g.fillTriangle(sx - 26, sy + 6 + b, sx + 26, sy + 6 - b, sx, sy - 7, rgb(110, 145, 170));
    g.fillTriangle(sx - 8, sy + 8, sx + 8, sy + 8, sx, sy - 13, 0xFFFF);
    g.fillCircle(sx, sy - 2, 3, rgb(0, 145, 255));
    int f = 4 + ((int)(t * 30) & 3);
    g.fillCircle(sx - 9, sy + 8, f, rgb(255, 145, 0)); g.fillCircle(sx + 9, sy + 8, f, rgb(255, 145, 0));
  }
  void drawObj(lgfx::LGFXBase& g, const Obj& o) const {
    if (o.z < -7) return;
    float sx, sy, s; project(o.x, o.y, o.z, sx, sy, s);
    float r = o.r * s; if (r < 1) r = 1;
    if (sx < -r || sx > SW + r || sy < -r || sy > SH + r) return;
    bool f = o.flash > 0;
    switch (o.k) {
      case ROCK: case BIGROCK:
        g.fillCircle(sx, sy, r, f ? 0xFFFF : o.z > 60 ? rgb(72, 72, 85) : rgb(145, 110, 85));
        g.fillCircle(sx - r * 0.3f, sy - r * 0.3f, r * 0.55f, f ? 0xFFFF : rgb(182, 145, 85));
        g.fillCircle(sx + r * 0.35f, sy + r * 0.2f, r * 0.22f, rgb(72, 36, 0)); break;
      case GEM: g.fillTriangle(sx, sy - r, sx - r, sy, sx + r, sy, rgb(110, 255, 85)); g.fillTriangle(sx, sy + r, sx - r, sy, sx + r, sy, rgb(0, 182, 0)); break;
      case STAR: g.fillCircle(sx, sy, r, rgb(255, 218, 0)); label(g, "3", sx, sy, clampf(r / 6, 1, 5), 0); break;
      case FIGHTER:
        g.fillTriangle(sx - r * 1.4f, sy - r * 0.5f, sx + r * 1.4f, sy - r * 0.5f, sx, sy + r * 0.6f, f ? 0xFFFF : rgb(218, 36, 85));
        g.fillCircle(sx, sy, r * 0.4f, rgb(255, 218, 0)); break;
      case SHOT: g.fillCircle(sx, sy, r + 1, rgb(255, 0, 0)); g.fillCircle(sx, sy, r * 0.5f, rgb(255, 218, 170)); break;
      case MOTHER:
        g.fillEllipse(sx, sy, r * 1.5f, r * 0.5f, f ? 0xFFFF : rgb(145, 72, 170)); g.fillEllipse(sx, sy - r * 0.3f, r * 0.7f, r * 0.45f, rgb(110, 218, 255));
        for (int i = -2; i <= 2; i++) g.fillCircle(sx + i * r * 0.5f, sy + r * 0.12f, r * 0.09f + 1, ((int)(t * 6) + i) & 1 ? rgb(255, 0, 0) : rgb(255, 218, 0));
        break;
    }
  }
};
