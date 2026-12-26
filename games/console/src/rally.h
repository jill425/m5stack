// ============================================================
//  SHIFT RALLY 的規則和畫面。
//  這個檔案不讀硬體：輸入用 Input 傳進來，聲音和震動用 events 傳出去。
// ============================================================
#pragma once
#include <string.h>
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
  struct Look { uint8_t skyT[3], skyB[3], far[3], near[3], grassA[3], grassB[3], roadA[3], roadB[3], edgeA[3], edgeB[3]; int tree, dark; };
  static const Look& look(int st) {
    static const Look L[NSTAGE] = {
      {{66, 150, 238}, {196, 228, 250}, {130, 172, 196}, {58, 128, 96}, {82, 168, 70}, {72, 154, 62}, {118, 112, 104}, {110, 104, 97}, {245, 245, 245}, {205, 60, 50}, SPR_PINE, 0},
      {{240, 128, 72}, {255, 214, 140}, {214, 120, 70}, {176, 86, 40}, {236, 180, 104}, {224, 166, 94}, {150, 116, 92}, {141, 108, 86}, {250, 240, 220}, {215, 70, 40}, SPR_CACTUS, 0},
      {{120, 165, 235}, {222, 232, 250}, {176, 200, 232}, {150, 178, 214}, {246, 248, 252}, {232, 238, 248}, {160, 176, 198}, {150, 166, 188}, {240, 60, 60}, {250, 250, 250}, SPR_SNOWPINE, 0},
      {{6, 8, 26}, {30, 34, 84}, {22, 30, 66}, {12, 20, 44}, {14, 42, 30}, {10, 34, 24}, {70, 70, 84}, {62, 62, 76}, {250, 214, 60}, {120, 104, 40}, SPR_PINE, 150},
    };
    return L[st];
  }
  struct Proj { float x, y, w; };
  Proj project(int i, float cx, float cy, float acc) const {
    float z = i * SEG - pos;
    if (z < 1.2f) z = 1.2f;
    float s = 200.0f / z;
    return {SW / 2 + (acc - cx) * s, HORIZON + (cy - hy[i]) * s, ROAD_HALF * s};
  }
  // 遠的東西加上天空的顏色
  float fogOf(int n) const { float v = info().view; return clampf((n - v * 0.3f) / (v * 0.7f), 0, 1) * 0.8f; }

  void drawWorld(lgfx::LGFXBase& g) const {
    const StageInfo& s = info();
    const Look& L = look(stage);
    static const uint8_t WHITE[3] = {255, 255, 255};
    int base = (int)(pos / SEG);
    if (base > s.segs - 3) base = s.segs - 3;
    float f = clampf(pos / SEG - base, 0, 1);
    float ground = hy[base] + (hy[base + 1] - hy[base]) * f;
    float cy = ground + 2.2f, cx = x * ROAD_HALF;

    art::vgrad(0, 150, L.skyT, L.skyB);
    if (L.dark) for (int i = 0; i < 40; i++) {     // 星星
      uint32_t h = (i + 3) * 2654435761u;
      art::blend((((h >> 4) % 480 - (int)(heading * 0.1f)) % 480 + 480) % 480 - 80, (h >> 14) % 100, 0xFFFF, 90 + (h >> 24) % 160);
    }
    art::ridge(heading * 0.2f, 98, 40, 150, tone(L.far, L.skyB, 0.35f));    // 遠山跟著轉彎移動
    art::ridge(heading * 0.35f + 170, 104, 26, 150, tone(L.near, L.skyB, 0.2f));
    g.fillRect(0, 140, SW, SH - 140, tone(L.grassB, L.skyB, 0.8f));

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
        float fog = fogOf(n);
        uint16_t gr = tone(alt ? L.grassA : L.grassB, L.skyB, fog), rd = tone(alt ? L.roadA : L.roadB, L.skyB, fog);
        uint16_t ed = tone(alt ? L.edgeA : L.edgeB, L.skyB, fog), mid = tone(WHITE, L.skyB, fog);
        if (i == s.segs - 20) rd = 0xFFFF;       // 終點線
        int y0 = b.y < 0 ? 0 : (int)b.y;
        float den = a.y - b.y;
        for (int y = y0; y < clip; y++) {
          float t = den > 0.01f ? clampf((y - b.y) / den, 0, 1) : 0;
          float mx = b.x + (a.x - b.x) * t, w = b.w + (a.w - b.w) * t, e = w * 0.09f + 1;
          art::hline(0, y, SW, gr);
          art::span(y, mx - w - e, mx + w + e, ed);
          art::span(y, mx - w, mx + w, rd);
          if (i % 3 == 0) { float d = w * 0.025f + 0.6f; art::span(y, mx - d, mx + d, mid); }     // 中央的虛線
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
      art::Fx fx;
      if (L.dark) { fx.tint = rgb(4, 8, 30); fx.amount = L.dark; }
      else { fx.tint = rgb(L.skyB[0], L.skyB[1], L.skyB[2]); fx.amount = (int)(fogOf(k) * 255); }
      for (int side = -1; side <= 1; side += 2) {
        uint32_t hsh = (i * 7919u + (side > 0 ? 104729u : 0)) * 2654435761u >> 16;
        float tx = p.x + side * (ROAD_HALF + 2.5f + hsh % 7) * m;
        if (hsh % 5 == 0 && tx > -90 && tx < SW + 90 && m > 0.7f && m < 70) art::at(L.tree, tx, p.y, m * (0.62f + (hsh >> 3) % 4 * 0.06f), fx);
      }
      if (i == s.segs - 20) {                    // 終點門
        g.fillRect(p.x - p.w * 1.2f, p.y - 5.2f * m, p.w * 2.4f, 1.1f * m + 1, rgb(230, 40, 40));
        g.fillRect(p.x - p.w * 1.2f, p.y - 5.2f * m, 0.3f * m + 1, 5.2f * m, 0xFFFF);
        g.fillRect(p.x + p.w * 1.2f, p.y - 5.2f * m, 0.3f * m + 1, 5.2f * m, 0xFFFF);
      }
      if (L.dark) fx.amount = 40;
      for (int c = 0; c < nc; c++) if (co[c].from == i || (i > co[c].from && i < co[c].to && (i - co[c].from) % 4 == 0)) {
        float bx = p.x - co[c].dir * (ROAD_HALF + 1.4f) * m;   // 彎道外側的箭頭牌
        if (m < 1.6f || m > 70) continue;
        art::at(co[c].dir < 0 ? SPR_SIGN_L : SPR_SIGN_R, bx, p.y, m * 1.15f, fx);
      }
    }
  }

  void drawCar(lgfx::LGFXBase& g) const {
    int cx = SW / 2 + (int)(last.steer * 9), cy = 186;
    if (offroad() && v > 3) cy += ((int)(clock * 40)) & 1 ? 2 : -1;
    if ((offroad() || skid) && v > 3) for (int i = 0; i < 6; i++) {
      int k = (int)(clock * 60) * 13 + i * 37;
      art::disc(cx + (i & 1 ? 34 : -34) + k % 13 - 6, cy - 2 - k % 11, 4 + k % 5, rgb(214, 204, 186), 130);
    }
    int fr = (int)lroundf(clampf(last.steer * 2.4f, -2, 2)) + 2;
    art::put((last.brake ? SPR_CARB_0 : SPR_CAR_0) + fr, cx, cy, 1);
    if (boost > 0) for (int sd = -1; sd <= 1; sd += 2) {
      int fl = ((int)(clock * 50)) & 3;
      art::disc(cx + sd * 15, cy - 3, 5 + fl, rgb(255, 140, 20), 210); art::disc(cx + sd * 15, cy - 3, 2.5f + fl * 0.5f, rgb(255, 240, 160), 240);
    }
  }

  // 傳給 iPad 的訊息是英文。Core2 的畫面顯示中文。
  static const char* zh(const char* m) {
    static const char* T[][2] = {{"PERFECT START", "完美起跑"}, {"PERFECT", "完美換檔"}, {"TOO EARLY", "太早換檔"}, {"TOO LATE", "太晚換檔"},
      {"OVER-REV!", "轉速太高！"}, {"GOOD DOWNSHIFT", "降檔成功"}, {"ENGINE HOT", "引擎過熱"}, {"FALSE START", "偷跑"}};
    for (auto& t : T) if (!strcmp(m, t[0])) return t[1];
    return m;
  }

  void drawHud(lgfx::LGFXBase& g) const {
    const uint16_t YEL = rgb(255, 208, 40), GRN = rgb(60, 230, 120), RED = rgb(255, 84, 60), CYAN = rgb(60, 210, 255), DIM = rgb(70, 78, 110);
    char b[24];
    art::panel(4, 4, 86, 32, 9, HUD_INK, 190);
    snprintf(b, sizeof(b), "%d:%04.1f", (int)time / 60, fmodf(time, 60));
    label(g, b, 47, 17, 2, 0xFFFF);
    g.fillRect(12, 29, 70, 2, DIM);                           // 路程
    g.fillRect(12, 29, 70 * clampf(pos / length(), 0, 1), 2, YEL);
    art::panel(222, 4, 94, 36, 9, HUD_INK, 190);
    snprintf(b, sizeof(b), "%d", (int)(v * 3.6f));
    label(g, b, 278, 22, 3, 0xFFFF, middle_right);
    label(g, "km/h", 311, 28, 1, rgb(170, 182, 215), middle_right);

    // 路書
    const Corner* c = nextCorner();
    if (phase == DRIVE && c && c->from * SEG - pos < noteDist()) {
      bool ok = gear > 0 && gear <= c->gear && v * 3.6f <= TOP_KMH[c->gear] * 1.05f;
      uint16_t col = ok ? GRN : RED;
      art::panel(110, 4, 100, 46, 11, col); art::panel(113, 7, 94, 40, 8, HUD_INK);
      int ax = c->dir < 0 ? 134 : 186, d = c->dir;
      g.drawWideLine(ax - d * 6, 15, ax + d * 8, 27, 2.6f, col); g.drawWideLine(ax + d * 8, 27, ax - d * 6, 39, 2.6f, col);
      snprintf(b, sizeof(b), "%d", c->gear);
      label(g, b, c->dir < 0 ? 180 : 140, 28, 3, col);
    }
    if (splitT > 0 && nSplit > 0 && bestSplits[nSplit - 1] > 0) {
      float d = splits[nSplit - 1] - bestSplits[nSplit - 1];
      snprintf(b, sizeof(b), "%+.2f", d);
      chip(g, b, 160, 68, 2, d <= 0 ? GRN : RED);
    }
    if (phase == COUNTDOWN) {
      art::panel(100, 58, 120, 40, 14, HUD_INK, 225);
      for (int i = 0; i < 3; i++) art::disc(126 + i * 34, 78, 12, i < lights ? rgb(255, 40, 30) : DIM);
      chip(g, trans == T_HGATE ? "開始時：推到 1 檔" : trans == T_SEQ ? "開始時：搖桿向上推" : "轉動 Core2 轉彎。按住螢幕：煞車", 160, 114, 1, 0xFFFF);
    }
    if (msgT > 0) chip(g, zh(msg), 160, 94, 2, msg[0] == 'P' || msg[0] == 'G' ? YEL : RED);

    // 儀表板：轉速、檔位、引擎
    g.fillRect(0, 204, SW, 36, HUD_INK);
    for (int i = 0; i < 25; i++) {
      float r = (i + 1) / 25.0f;
      uint16_t col = r > SWEET_HI ? RED : (r >= SWEET_LO ? CYAN : (r > 0.6f ? YEL : GRN));
      int h = 8 + i / 2;
      g.fillRoundRect(6 + i * 7, 228 - h, 5, h, 1, rev >= r - 0.02f ? col : rgb(40, 46, 76));
    }
    g.fillRoundRect(6, 232, 173, 4, 2, rgb(70, 24, 30));
    if (engine > 1) g.fillRoundRect(6, 232, 1.73f * engine, 4, 2, limp > 0 ? RED : GRN);
    if (gear) snprintf(b, sizeof(b), "%d", gear); else snprintf(b, sizeof(b), "N");
    label(g, b, 204, 223, 3, sweet() ? CYAN : (limiter() ? RED : 0xFFFF));
    drawGate(g, 270, 222);
  }

  void drawGate(lgfx::LGFXBase& g, int cx, int cy) const {
    const uint16_t line = rgb(90, 98, 130), YEL = rgb(255, 208, 40);
    if (trans == T_AUTO) { label(g, "自動", cx, cy, 2, rgb(170, 182, 215)); return; }
    if (trans == T_HGATE) {
      g.drawFastHLine(cx - 24, cy, 49, line);
      for (int i = 0; i < 3; i++) g.drawFastVLine(cx - 24 + i * 24, cy - 9, 19, line);
      char b[2] = {0, 0};
      for (int k = 1; k <= 6; k++) {
        int kx = cx - 24 + (k - 1) / 2 * 24, ky = cy + (k & 1 ? -9 : 9);
        art::disc(kx, ky, 7.5f, k == gear ? YEL : HUD_INK);
        b[0] = '0' + k;
        label(g, b, kx, ky + 1, 1, k == gear ? HUD_INK : 0xFFFF);
      }
    } else {
      g.fillTriangle(cx, cy - 14, cx - 9, cy - 4, cx + 9, cy - 4, last.sy < -0.5f ? YEL : line);
      g.fillTriangle(cx, cy + 14, cx - 9, cy + 4, cx + 9, cy + 4, last.sy > 0.5f ? YEL : line);
    }
    art::disc(cx + last.sx * 28, cy + last.sy * 12, 3, rgb(255, 60, 50));
  }
};

}  // namespace rally
