// ============================================================
//  SHIFT RALLY 的規則和畫面。
//  這個檔案不讀硬體：輸入用 Input 傳進來，聲音和震動用 events 傳出去。
// ============================================================
#pragma once
#include "gfx.h"

namespace rally {

// ===== 可調參數 =====
static const float TOP_KMH[7] = {0, 55, 85, 115, 150, 185, 220};   // 每一檔的極速
static const float ENGINE     = 11.0f;   // 加速的力量
static const float BRAKE      = 15.0f;   // 煞車的力量
static const float STEER      = 1.6f;    // 轉向的力量。數字越大，過彎越簡單。
static const float SWEET_LO   = 0.84f;   // 完美換檔的轉速範圍（1.0 = 紅線）
static const float SWEET_HI   = 0.985f;
// ====================

static const int   HORIZON = 92;
static const float SEG = 5.0f;           // 一段路的長度（公尺）
static const int   MAX_SEG = 760, MAX_CORNER = 60, NSTAGE = 4, NSPLIT = 4;
static const float ROAD_HALF = 3.2f;

enum Event : uint32_t {
  EV_SHIFT = 1, EV_PERFECT = 2, EV_OVERREV = 4, EV_NOTE_L = 8, EV_NOTE_R = 16, EV_LIGHT = 32,
  EV_GO = 64, EV_FINISH = 128, EV_SPLIT = 256, EV_BLOWN = 512, EV_FALSE = 1024
};

struct Input {
  float steer = 0;      // -1（左）到 1（右）
  bool  brake = false;
  int   gate = 0;       // H 型檔位：0 = 沒有，1 到 6
  int   seq = 0;        // 順序式：+1 升檔，-1 降檔
  float sx = 0, sy = 0; // 搖桿的位置，只用來畫圖
};

// 換檔方式。沒有搖桿時使用 AUTO。
enum Trans : uint8_t { T_HGATE, T_SEQ, T_AUTO };

struct StageInfo {
  const char* name;
  uint32_t seed;
  int   segs, minGear;
  float slip;                 // 橫向反應。數字越小，路面越滑。
  float hill;
  int   view;                 // 看得到幾段路
  float gold, silver, bronze; // 獎牌的時間（秒）
  uint16_t sky, sky2, hills, grassA, grassB, roadA, roadB, edge, tree;
};
inline const StageInfo& stageInfo(int i) {
  static const StageInfo S[NSTAGE] = {
    {"FOREST", 11, 520, 3, 9.0f, 5, 60, 59, 65, 76,
     rgb(80, 180, 255), rgb(180, 220, 255), rgb(36, 110, 85), rgb(36, 145, 0), rgb(36, 110, 0),
     rgb(110, 110, 85), rgb(145, 110, 85), rgb(255, 255, 255), rgb(0, 72, 0)},
    {"DESERT", 29, 640, 2, 7.0f, 9, 60, 94, 104, 116,
     rgb(255, 145, 85), rgb(255, 218, 85), rgb(182, 72, 0), rgb(255, 182, 85), rgb(218, 145, 85),
     rgb(145, 110, 85), rgb(145, 72, 0), rgb(255, 72, 0), rgb(0, 110, 0)},
    {"SNOW", 47, 640, 2, 3.6f, 7, 45, 97, 107, 118,
     rgb(145, 182, 255), rgb(218, 218, 255), rgb(182, 218, 255), rgb(255, 255, 255), rgb(218, 218, 255),
     rgb(145, 182, 255), rgb(145, 182, 170), rgb(255, 0, 0), rgb(0, 110, 85)},
    {"NIGHT", 83, 720, 2, 8.0f, 6, 17, 93, 103, 116,
     rgb(0, 0, 0), rgb(0, 0, 85), rgb(0, 36, 85), rgb(0, 36, 0), rgb(0, 0, 0),
     rgb(72, 72, 85), rgb(72, 36, 85), rgb(255, 218, 0), rgb(0, 72, 85)},
  };
  return S[i];
}

// 搖桿的位置換成 H 型檔位。y 向下是正的。
//   1  3  5
//   2  4  6
inline int gateOf(float sx, float sy) {
  if (sx * sx + sy * sy < 0.55f * 0.55f) return 0;
  float a = atan2f(fabsf(sx), fabsf(sy));        // 0 = 直上或直下
  if (a > 1.27f) return 0;                       // 太接近水平
  int col = a < 0.42f ? 1 : (sx < 0 ? 0 : 2);
  return col * 2 + (sy < 0 ? 1 : 2);
}

struct Corner { int16_t from, to; int8_t dir, gear; };

class Race {
 public:
  enum Phase { COUNTDOWN, DRIVE, DONE } phase = COUNTDOWN;
  uint32_t events = 0;
  int   stage = 0, gear = 0, perfects = 0, streak = 0, nSplit = 0;
  Trans trans = T_HGATE;
  bool  assist = false;                                   // 簡單：幫忙煞車和轉彎
  float time = 0, v = 0, x = 0, rev = 0, engine = 100;   // v：公尺／秒。x：-1 到 1 是路面。
  float splits[NSPLIT] = {0};
  float bestSplits[NSPLIT] = {0};                         // 0 = 沒有紀錄

  void begin(int st, Trans tr, bool help = false) {
    stage = st; trans = tr; assist = help;
    build();
    phase = COUNTDOWN; events = 0; count = 3.6f; lights = 0;
    gear = perfects = streak = nSplit = 0;
    time = v = x = lat = rev = pos = heading = splitT = 0;
    engine = 100; limp = cut = boost = grip = stall = msgT = limT = clock = 0;
    noted = -1; gatePrev = 0; gateT = 0; launched = false; msg = "";
  }

  float length() const { return (info().segs - 20) * SEG; }
  float position() const { return pos; }
  bool  offroad() const { return fabsf(x) > 1.0f; }
  bool  limiter() const { return phase == DRIVE && gear > 0 && rev >= 0.995f; }
  bool  sweet() const { return gear > 0 && gear < 6 && rev >= SWEET_LO && rev <= SWEET_HI; }
  bool  skidding() const { return skid && v > 8; }
  bool  throttle() const { return phase == DRIVE ? (!last.brake && cut <= 0 && stall <= 0) : (phase == COUNTDOWN && last.brake); }
  int   medal() const {
    const StageInfo& s = info();
    return time <= s.gold ? 3 : (time <= s.silver ? 2 : (time <= s.bronze ? 1 : 0));
  }
  // 給 iPad 畫面使用
  const StageInfo& info() const { return stageInfo(stage); }
  float curveAt(int i) const { return curve[i]; }
  float heightAt(int i) const { return hy[i]; }
  int   corners() const { return nc; }
  const Corner& corner(int i) const { return co[i]; }
  int   lightsOn() const { return lights; }
  bool  boosting() const { return boost > 0; }
  bool  limping() const { return limp > 0; }
  const char* message() const { return msgT > 0 ? msg : ""; }
  // 剛過分段點時的時間差。沒有就回傳 false。
  bool  splitDelta(float& d) const {
    if (splitT <= 0 || nSplit == 0 || bestSplits[nSplit - 1] <= 0) return false;
    d = splits[nSplit - 1] - bestSplits[nSplit - 1];
    return true;
  }
  const Corner* nextCorner() const {
    for (int i = 0; i < nc; i++) if (co[i].to * SEG > pos) return &co[i];
    return nullptr;
  }

  void update(const Input& in0, float dt) {
    clock += dt;
    last = in0;
    const Input& in = last;
    if (assist && phase == DRIVE) help();
    if (msgT > 0) msgT -= dt;
    int want = wantedGear(last, dt);
    if (phase == COUNTDOWN) {
      count -= dt;
      int l = count > 3 ? 0 : 3 - (int)ceilf(count) + 1;
      if (l > lights && l <= 3) { lights = l; events |= EV_LIGHT; }
      rev = 0.25f + (in.brake ? 0.5f : 0) + 0.03f * sinf(clock * 30);
      if (want == 1 && gear == 0) { gear = 1; stall = 1.0f; say("FALSE START", 1.2f); events |= EV_FALSE; }
      if (count <= 0) { phase = DRIVE; events |= EV_GO; if (stall <= 0) say("GO!", 0.8f); }
      return;
    }
    if (phase == DONE) { v *= 1 - 1.2f * dt; pos += v * dt; if (pos > (info().segs - 2) * SEG) pos = (info().segs - 2) * SEG; return; }

    time += dt;
    if (stall > 0) stall -= dt;
    if (boost > 0) boost -= dt;
    if (grip > 0) grip -= dt;
    if (cut > 0) cut -= dt;
    if (limp > 0) { limp -= dt; if (limp <= 0) engine = 50; }
    if (want && want != gear) shift(want);

    // ---- 引擎 ----
    float top = gear ? TOP_KMH[gear] / 3.6f : 1;
    float target = gear ? v / top : 0.25f;
    rev += (clampf(target, 0.12f, 1.0f) - rev) * clampf(dt * 18, 0, 1);
    if (gear && v < top * 0.985f) limT = 0;
    float a = 0;
    if (gear && !in.brake && cut <= 0 && stall <= 0) {
      if (v < top) a = ENGINE * torque(v / top) / powf(gear, 0.72f);
      if (boost > 0) a *= 1.5f + 0.08f * (streak > 5 ? 5 : streak);
      if (limp > 0) a *= 0.4f;
    }
    if (gear && v > top) a -= 8;                 // 引擎煞車
    if (gear && v >= top * 0.985f) {             // 一直頂到紅線，引擎會受傷
      limT += dt;
      if (limT > 1.0f) hurtEngine(14 * dt);
    }
    if (in.brake) a -= BRAKE;
    a -= 0.00055f * v * v + 0.15f;
    if (offroad()) a -= v > 11 ? 13 : 0;
    v += a * dt;
    if (v < 0) v = 0;

    // ---- 轉向 ----
    const Corner* c = nextCorner();
    float push = 0;
    skid = false;
    if (c && pos >= c->from * SEG) {
      float safe = TOP_KMH[c->gear] / 3.6f, q = v / safe;
      float in01 = clampf((pos - c->from * SEG) / 15, 0, 1);
      push = c->dir * q * q * in01;
      skid = q > 1.12f;
      heading += c->dir * v * dt * (6 - c->gear) * 0.6f;
    }
    float power = STEER * clampf(v / 14, 0, 1) * (grip > 0 ? 1.15f : 1.0f);
    float want_lat = in.steer * power - push;
    lat += (want_lat - lat) * clampf(info().slip * dt, 0, 1);
    x += lat * dt;
    if (fabsf(x) > 1.6f) { x = x > 0 ? 1.6f : -1.6f; lat = 0; }

    pos += v * dt;
    if (c) {   // 路書：大約提早 3 秒
      int id = c - co;
      if (id > noted && c->from * SEG - pos < noteDist()) { noted = id; events |= c->dir < 0 ? EV_NOTE_L : EV_NOTE_R; }
    }
    if (nSplit < NSPLIT && pos >= length() * (nSplit + 1) / NSPLIT) {
      splits[nSplit++] = time;
      splitT = 2.0f;
      if (nSplit == NSPLIT) { phase = DONE; events |= EV_FINISH; }
      else events |= EV_SPLIT;
    }
    if (splitT > 0) splitT -= dt;
  }

  void draw(lgfx::LGFXBase& g) {
    drawWorld(g);
    drawCar(g);
    drawHud(g);
  }

 private:
  float   curve[MAX_SEG], hy[MAX_SEG];
  Corner  co[MAX_CORNER];
  int     nc = 0, lights = 0, noted = -1, gatePrev = 0;
  float   pos = 0, lat = 0, heading = 0, count = 0, limp = 0, cut = 0, boost = 0, grip = 0, stall = 0;
  float   msgT = 0, limT = 0, clock = 0, gateT = 0, splitT = 0;
  bool    launched = false, skid = false;
  const char* msg = "";
  Input   last;
  uint32_t rs = 1;

  float noteDist() const { return clampf(v * 3.0f, 70, 200); }
  void say(const char* m, float t) { msg = m; msgT = t; }
  uint32_t rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
  int range(int a, int b) { return a + rnd() % (b - a + 1); }

  static float torque(float r) {
    if (r < 0.35f) return 0.3f + r * 0.9f;       // 轉速太低，沒有力
    if (r < 0.75f) return 0.615f + (r - 0.35f) * 0.96f;
    return 1.0f - (r - 0.75f) * 0.5f;
  }

  // 每次都用相同的 seed，所以賽道固定，可以比較時間
  void build() {
    const StageInfo& s = info();
    rs = s.seed * 2654435761u + 1;
    for (int i = 0; i < 5; i++) rnd();
    nc = 0;
    float p1 = range(0, 62) / 10.0f, p2 = range(0, 62) / 10.0f;
    for (int i = 0; i < s.segs; i++) {
      curve[i] = 0;
      float fade = clampf(i / 25.0f, 0, 1);
      hy[i] = fade * s.hill * (sinf(i * 0.055f + p1) * 0.6f + sinf(i * 0.127f + p2) * 0.3f);
    }
    int at = 34, dir = range(0, 1) ? 1 : -1;
    while (nc < MAX_CORNER) {
      static const float BEND[] = {0, 0, 0.42f, 0.28f, 0.18f, 0.11f};
      int g = range(s.minGear, 5);
      int len = g == 2 ? range(8, 12) : (g == 3 ? range(10, 16) : range(12, 24));
      if (at + len > s.segs - 34) break;
      co[nc++] = {(int16_t)at, (int16_t)(at + len), (int8_t)dir, (int8_t)g};
      for (int i = 0; i < len; i++) {
        float e = clampf((i < len - i ? i + 1 : len - i) / 3.0f, 0, 1);
        curve[at + i] = dir * BEND[g] * e;
      }
      int gap = range(0, 9);                     // 有時是連續彎，有時是長直線
      at += len + (gap < 4 ? range(9, 14) : (gap < 8 ? range(17, 30) : range(42, 60)));
      if (range(0, 9) < 7) dir = -dir;
    }
  }

  // 位置要停住一下才算，所以經過 3 檔不會誤打
  int wantedGear(const Input& in, float dt) {
    if (trans == T_AUTO) {
      if (phase != DRIVE || cut > 0) return 0;
      if (gear == 0) return 1;
      float k = v * 3.6f;
      if (gear < 6 && k > TOP_KMH[gear] * 0.93f && !in.brake) return gear + 1;
      if (gear > 1 && k < TOP_KMH[gear - 1] * 0.74f) return gear - 1;
      return 0;
    }
    if (trans == T_SEQ) {
      if (!in.seq) return 0;
      int w = gear + in.seq;
      return w < 1 ? 0 : (w > 6 ? 0 : w);
    }
    if (in.gate != gatePrev) { gatePrev = in.gate; gateT = 0; return 0; }
    gateT += dt;
    return gateT >= 0.03f ? in.gate : 0;
  }

  // 簡單難度：太快時自動煞車，並且幫忙一點轉彎
  void help() {
    const Corner* c = nextCorner();
    float push = 0;
    if (c) {
      float safe = TOP_KMH[c->gear] / 3.6f * 0.96f, d = c->from * SEG - pos;
      if (v > safe && (d <= 0 || d < (v * v - safe * safe) / (2 * BRAKE * 0.75f))) last.brake = true;
      if (d <= 0) push = c->dir * (v / safe) * (v / safe) / STEER;
    }
    last.steer = clampf(last.steer * 0.8f + push * 0.3f - x * 0.2f, -1, 1);
  }

  void hurtEngine(float d) {
    if (trans == T_AUTO) return;
    if (limp > 0) return;
    engine -= d;
    if (engine <= 0) { engine = 0; limp = 4; streak = 0; say("ENGINE HOT", 1.5f); events |= EV_BLOWN; }
  }

  void shift(int g) {
    int old = gear;
    float r = old ? v * 3.6f / TOP_KMH[old] : 0, nr = v * 3.6f / TOP_KMH[g];
    gear = g;
    cut = 0.10f;
    events |= EV_SHIFT;
    if (trans == T_AUTO) { cut = 0.14f; launched = true; return; }
    if (old == 0) {                              // 起跑
      if (!launched && g == 1 && time < 0.45f) { boost = 1.3f; perfects++; streak++; say("PERFECT START", 1.0f); events |= EV_PERFECT; }
      launched = true;
      return;
    }
    if (g > old) {
      if (g == old + 1 && r >= SWEET_LO && r <= SWEET_HI) {
        streak++; perfects++; boost = 0.6f; cut = 0.03f;
        say("PERFECT", 0.6f); events |= EV_PERFECT;
      } else { streak = 0; say(r < SWEET_LO ? "TOO EARLY" : "TOO LATE", 0.6f); }
    } else if (nr > 1.14f) {                     // 降太多檔，轉速超過紅線
      streak = 0; v *= 0.88f; cut = 0.4f; hurtEngine(34);
      say("OVER-REV!", 1.0f); events |= EV_OVERREV;
    } else if (nr > 0.68f) {
      grip = 1.6f; perfects++; streak++;
      say("GOOD DOWNSHIFT", 0.6f); events |= EV_PERFECT;
    }
  }

  // ---------- 畫面 ----------
  struct Proj { float x, y, w; };
  Proj project(int i, float cx, float cy, float acc) const {
    float z = i * SEG - pos;
    if (z < 1.2f) z = 1.2f;
    float s = 200.0f / z;
    return {SW / 2 + (acc - cx) * s, HORIZON + (cy - hy[i]) * s, ROAD_HALF * s};
  }

  void drawWorld(lgfx::LGFXBase& g) const {
    const StageInfo& s = info();
    int base = (int)(pos / SEG);
    if (base > s.segs - 3) base = s.segs - 3;
    float f = clampf(pos / SEG - base, 0, 1);
    float ground = hy[base] + (hy[base + 1] - hy[base]) * f;
    float cy = ground + 2.2f, cx = x * ROAD_HALF;

    g.fillRect(0, 0, SW, 56, s.sky);
    g.fillRect(0, 56, SW, 90, s.sky2);
    int h = (int)(heading * 0.35f);              // 遠山跟著轉彎移動
    for (int i = -1; i < 6; i++) {
      int m = (((i * 80 - h) % 480) + 480) % 480 - 80;
      g.fillTriangle(m - 70, 150, m, 62 + ((i + 6) % 3) * 9, m + 70, 150, s.hills);
    }

    // 從近畫到遠。被山坡擋住的路不畫。
    static const int MAXV = 62;
    Proj pr[MAXV]; bool vis[MAXV];
    int n = 0, clip = SH;
    float acc = 0, dx = -curve[base] * f;
    Proj a = project(base, cx, cy, 0);
    for (; n < s.view && base + n + 1 < s.segs; n++) {
      int i = base + n;
      acc += dx; dx += curve[i];
      Proj b = project(i + 1, cx, cy, acc);
      pr[n] = b; vis[n] = b.y < clip;
      if (vis[n]) {
        bool alt = (i / 2) & 1;
        uint16_t gr = alt ? s.grassA : s.grassB, rd = alt ? s.roadA : s.roadB, ed = alt ? s.edge : rgb(110, 110, 85);
        if (i == s.segs - 20) rd = 0xFFFF;       // 終點線
        int y0 = b.y < 0 ? 0 : (int)b.y;
        float den = a.y - b.y;
        for (int y = y0; y < clip; y++) {
          float t = den > 0.01f ? clampf((y - b.y) / den, 0, 1) : 0;
          float mx = b.x + (a.x - b.x) * t, w = b.w + (a.w - b.w) * t;
          int l = (int)clampf(mx - w, -1, SW), r = (int)clampf(mx + w, -1, SW), e = (int)(w * 0.09f) + 1;
          g.drawFastHLine(0, y, SW, gr);
          if (r > l) {
            g.drawFastHLine(l - e, y, r - l + 2 * e, ed);
            g.drawFastHLine(l, y, r - l, rd);
            int d = (int)(w * 0.025f) + 1;               // 中央的虛線
            if (i % 3 == 0 && mx > d && mx < SW - d) g.drawFastHLine(mx - d, y, 2 * d, 0xFFFF);
          }
        }
        clip = y0;
      }
      a = b;
    }
    // 路邊的東西：從遠畫到近
    for (int k = n - 1; k >= 1; k--) {
      if (!vis[k]) continue;
      int i = base + k + 1;
      const Proj& p = pr[k];
      float m = p.w / ROAD_HALF;                 // 1 公尺有幾個像素
      for (int side = -1; side <= 1; side += 2) {
        uint32_t hsh = (i * 7919u + (side > 0 ? 104729u : 0)) * 2654435761u >> 16;
        if (hsh % 5 == 0) tree(g, p.x + side * (ROAD_HALF + 2.5f + hsh % 7) * m, p.y, m, s);
      }
      if (i == s.segs - 20) {                    // 終點門
        g.fillRect(p.x - p.w * 1.2f, p.y - 5.2f * m, p.w * 2.4f, 1.1f * m + 1, rgb(255, 0, 0));
        g.fillRect(p.x - p.w * 1.2f, p.y - 5.2f * m, 0.3f * m + 1, 5.2f * m, 0xFFFF);
        g.fillRect(p.x + p.w * 1.2f, p.y - 5.2f * m, 0.3f * m + 1, 5.2f * m, 0xFFFF);
      }
      for (int c = 0; c < nc; c++) if (co[c].from == i || (i > co[c].from && i < co[c].to && (i - co[c].from) % 4 == 0)) {
        float bx = p.x - co[c].dir * (ROAD_HALF + 1.0f) * m;   // 彎道外側的箭頭牌
        float q = 0.9f * m;
        if (q < 2 || q > 60) continue;
        g.fillRect(bx - q, p.y - 2.2f * q, 2 * q, 1.4f * q, rgb(255, 0, 0));
        float d = co[c].dir * q * 0.6f, my = p.y - 1.5f * q;
        g.fillTriangle(bx + d, my, bx - d, my - q * 0.5f, bx - d, my + q * 0.5f, 0xFFFF);
      }
    }
  }

  void tree(lgfx::LGFXBase& g, float x0, float y, float m, const StageInfo& s) const {
    if (x0 < -60 || x0 > SW + 60 || m > 60) return;
    float h = 4.2f * m, w = 1.4f * m;
    if (stage == 1) {                            // 仙人掌
      g.fillRect(x0 - w * 0.2f, y - h * 0.7f, w * 0.4f + 1, h * 0.7f, s.tree);
      g.fillRect(x0 - w * 0.7f, y - h * 0.5f, w * 1.4f + 1, w * 0.3f + 1, s.tree);
      return;
    }
    g.fillRect(x0 - w * 0.12f, y - h * 0.25f, w * 0.24f + 1, h * 0.25f, rgb(110, 72, 0));
    g.fillTriangle(x0 - w, y - h * 0.2f, x0 + w, y - h * 0.2f, x0, y - h, s.tree);
    if (stage == 2) g.fillTriangle(x0 - w * 0.4f, y - h * 0.68f, x0 + w * 0.4f, y - h * 0.68f, x0, y - h, 0xFFFF);
  }

  void drawCar(lgfx::LGFXBase& g) const {
    int cx = SW / 2 + (int)(last.steer * 9), cy = 190, lean = (int)(last.steer * 4);
    if (offroad() && v > 3) cy += ((int)(clock * 40)) & 1 ? 2 : -1;
    if ((offroad() || skid) && v > 3) for (int i = 0; i < 6; i++) {
      int k = (int)(clock * 60) * 13 + i * 37;
      g.fillCircle(cx + (i & 1 ? 26 : -26) + k % 13 - 6, cy + 2 - k % 11, 3 + k % 4, rgb(182, 182, 170));
    }
    if (boost > 0) { g.fillTriangle(cx - 16, cy - 2, cx - 8, cy - 2, cx - 12, cy + 10, rgb(255, 180, 0)); g.fillTriangle(cx + 8, cy - 2, cx + 16, cy - 2, cx + 12, cy + 10, rgb(255, 180, 0)); }
    g.fillRect(cx - 28, cy - 12, 10, 14, 0);     // 輪胎
    g.fillRect(cx + 18, cy - 12, 10, 14, 0);
    g.fillRoundRect(cx - 27, cy - 24, 54, 20, 4, rgb(0, 72, 255));
    g.fillRoundRect(cx - 19 + lean, cy - 39, 38, 18, 5, rgb(0, 72, 255));
    g.fillRect(cx - 15 + lean, cy - 36, 30, 11, rgb(36, 72, 85));
    g.fillRect(cx - 24 + lean, cy - 43, 48, 4, rgb(255, 218, 0));
    g.fillRect(cx - 3, cy - 24, 6, 13, 0xFFFF);
    uint16_t br = last.brake ? rgb(255, 0, 0) : rgb(145, 0, 0);
    g.fillRect(cx - 25, cy - 20, 9, 5, br);
    g.fillRect(cx + 16, cy - 20, 9, 5, br);
  }

  static void box(lgfx::LGFXBase& g, const char* t, int cx, int cy, float sz, uint16_t c) {
    g.setTextDatum(middle_center);
    g.setTextSize(sz);
    int w = g.textWidth(t) + 8;
    g.fillRect(cx - w / 2, cy - (int)(sz * 5) - 1, w, (int)(sz * 10) + 2, 0);
    g.setTextColor(c);
    g.drawString(t, cx, cy);
  }

  void drawHud(lgfx::LGFXBase& g) const {
    char b[24];
    snprintf(b, sizeof(b), "%d:%04.1f", (int)time / 60, fmodf(time, 60));
    box(g, b, 44, 12, 2, 0xFFFF);
    snprintf(b, sizeof(b), "%3d", (int)(v * 3.6f));
    box(g, b, 280, 14, 2.5f, 0xFFFF);
    g.setTextSize(1); g.setTextColor(0xFFFF, 0); g.drawString("km/h", 280, 34);
    // 路程
    g.fillRect(4, 28, 80, 4, 0);
    g.fillRect(4, 28, 80 * clampf(pos / length(), 0, 1), 4, rgb(255, 218, 0));

    // 路書
    const Corner* c = nextCorner();
    if (phase == DRIVE && c && c->from * SEG - pos < noteDist()) {
      bool ok = gear > 0 && gear <= c->gear && v * 3.6f <= TOP_KMH[c->gear] * 1.05f;
      uint16_t col = ok ? rgb(0, 255, 0) : rgb(255, 72, 0);
      g.fillRoundRect(112, 4, 96, 44, 6, 0);
      g.drawRoundRect(112, 4, 96, 44, 6, col);
      int ax = c->dir < 0 ? 136 : 184, d = c->dir * 14;
      g.fillTriangle(ax + d, 26, ax - d / 3, 12, ax - d / 3, 40, col);
      snprintf(b, sizeof(b), "%d", c->gear);
      g.setTextDatum(middle_center); g.setTextSize(5); g.setTextColor(col);
      g.drawString(b, c->dir < 0 ? 180 : 140, 27);
    }
    if (splitT > 0 && nSplit > 0 && bestSplits[nSplit - 1] > 0) {
      float d = splits[nSplit - 1] - bestSplits[nSplit - 1];
      snprintf(b, sizeof(b), "%+.2f", d);
      box(g, b, 160, 64, 2, d <= 0 ? rgb(0, 255, 0) : rgb(255, 72, 0));
    }
    if (phase == COUNTDOWN) {
      g.fillRoundRect(100, 58, 120, 40, 8, 0);
      for (int i = 0; i < 3; i++) g.fillCircle(126 + i * 34, 78, 13, i < lights ? rgb(255, 0, 0) : rgb(72, 72, 85));
      box(g, trans == T_HGATE ? "At GO: push to gear 1" : trans == T_SEQ ? "At GO: push UP" : "Turn Core2 to steer. Hold the screen: brake.", 160, 112, 1, 0xFFFF);
    }
    if (msgT > 0) {
      bool good = msg[0] == 'P' || msg[0] == 'G';
      box(g, msg, 160, 90, 2, good ? rgb(255, 218, 0) : rgb(255, 72, 0));
    }

    // 儀表板：轉速、檔位、引擎
    g.fillRect(0, 204, SW, 36, 0);
    for (int i = 0; i < 25; i++) {
      float r = (i + 1) / 25.0f;
      uint16_t col = r > SWEET_HI ? rgb(255, 0, 0) : (r >= SWEET_LO ? rgb(0, 218, 255) : (r > 0.6f ? rgb(255, 218, 0) : rgb(0, 218, 0)));
      int h = 8 + i / 2;
      if (rev >= r - 0.02f) g.fillRect(6 + i * 7, 228 - h, 5, h, col);
      else g.drawRect(6 + i * 7, 228 - h, 5, h, rgb(72, 72, 85));
    }
    g.fillRect(6, 232, 173, 4, rgb(72, 0, 0));
    g.fillRect(6, 232, 1.73f * engine, 4, limp > 0 ? rgb(255, 0, 0) : rgb(0, 218, 0));
    if (gear) snprintf(b, sizeof(b), "%d", gear); else snprintf(b, sizeof(b), "N");
    g.setTextDatum(middle_center);
    g.setTextSize(4);
    g.setTextColor(sweet() ? rgb(0, 218, 255) : (limiter() ? rgb(255, 0, 0) : 0xFFFF));
    g.drawString(b, 204, 223);
    drawGate(g, 270, 222);
  }

  void drawGate(lgfx::LGFXBase& g, int cx, int cy) const {
    uint16_t line = rgb(110, 110, 85);
    if (trans == T_AUTO) { box(g, "AUTO", cx, cy, 2, 0xFFFF); return; }
    if (trans == T_HGATE) {
      g.drawFastHLine(cx - 24, cy, 49, line);
      for (int i = 0; i < 3; i++) g.drawFastVLine(cx - 24 + i * 24, cy - 11, 23, line);
      char b[2] = {0, 0};
      g.setTextSize(1);
      for (int k = 1; k <= 6; k++) {
        int kx = cx - 24 + (k - 1) / 2 * 24, ky = cy + (k & 1 ? -11 : 11);
        g.fillCircle(kx, ky, 6, k == gear ? rgb(255, 218, 0) : 0);
        b[0] = '0' + k;
        g.setTextColor(k == gear ? 0 : 0xFFFF);
        g.drawString(b, kx, ky);
      }
    } else {
      g.fillTriangle(cx, cy - 14, cx - 9, cy - 4, cx + 9, cy - 4, last.sy < -0.5f ? rgb(255, 218, 0) : line);
      g.fillTriangle(cx, cy + 14, cx - 9, cy + 4, cx + 9, cy + 4, last.sy > 0.5f ? rgb(255, 218, 0) : line);
    }
    g.fillCircle(cx + last.sx * 28, cy + last.sy * 12, 3, rgb(255, 0, 0));
  }
};

}  // namespace rally
