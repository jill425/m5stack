// ============================================================
//  CORE2 GAMES  -  啟動器和 4 款遊戲
//  RACE 打檔賽車、SPACE 太空射擊、SNOWMAN 打雪人、RUN 無限跑酷
//
//  搖桿：自動偵測。有 Joystick2（紅色 Port A）時可以打檔。沒有時用傾斜和觸控
//  iPad：連上時，畫面和聲音在 iPad。沒有連上時，全部在 Core2
//  A = 暫停、回到上一頁（首頁的 A = 設定），B = 小聲，C = 大聲
//
//  遊戲規則在 rally.h、space.h、snow.h、run.h。iPad 的網頁在 web/
// ============================================================
#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include "rally.h"
#include "space.h"
#include "snow.h"
#include "run.h"
#include "joystick2.h"
#include "carsound.h"
#include "racejson.h"
#include "cast.h"

// ===== 可調參數 =====
static const float TILT_FULL = 0.42f;   // 傾斜到底的量（單位 g）。數字越小，越靈敏
static const float TILT_DEAD = 0.03f;   // 中間沒有反應的範圍
static const int   SWIPE = 28;          // 滑動多少像素才算滑動
static const int   ENGINE_VOL = 150;    // 賽車聲的音量 0~255。0 = 關閉
// ====================

using rally::Race;
using rally::NSTAGE;
using rally::NSPLIT;
using rally::Trans;

M5Canvas cv(&M5.Display);
Preferences prefs;
Joystick2 joy;
StickMap stickMap;
Race race;
rally::Input rin;
SpaceGame space;
SnowGame snow;
RunGame runner;

enum GameId { G_RACE, G_SPACE, G_SNOW, G_RUN, NGAME };
Game* const GAMES[NGAME] = {nullptr, &space, &snow, &runner};
const char* const GNAME[NGAME] = {"RACE", "SPACE", "SNOWMAN", "RUN"};
const char* const LEVELS[] = {"EASY", "NORMAL", "HARD"};
const char* const GEARS[] = {"H-GATE 1-6", "UP / DOWN", "AUTO"};
const char* const IPADS[] = {"AUTO", "ON", "OFF"};

// 數字也會傳給 iPad。修改時，web/app.js 也要一起改
enum Mode { MENU, SETUP, PLAY, PAUSED, RESULT, LINK, READY, SETTINGS };
Mode mode = MENU;
uint32_t modeAt = 0, lastUs = 0, vibUntil = 0;

struct TiltMap { uint32_t magic; int8_t axis, sign; };
static const uint32_t TILT_MAGIC = 0x544C5431;
TiltMap tilt = {TILT_MAGIC, 0, 1};      // 預設值和 arcade 相同。方向不對時，在設定裡學習
int   upSign = -1;                      // 螢幕上方的方向
float tx = 0, ty = 0, neutralX = 0, neutralY = 0;

struct Saved {                          // 記住的設定
  uint32_t magic;
  uint8_t vol, ipad, stage, gears, help, level[NGAME], sel;
} cfg = {0, 6, 0, 0, 0, 1, {0, 1, 1, 1}, 0};
static const uint32_t CFG_MAGIC = 0x43474D31;
struct Record { float t[NSPLIT]; };     // t[3] 是總時間。0 = 沒有紀錄
Record   rec[NSTAGE][4];                // 3 種換檔，第 4 個是使用 HELP 的紀錄
uint32_t best[NGAME][3];

Pad   pad;
int   navX = 0, navY = 0;               // 搖桿推一次 = 1 或 -1
int   touchX = 0, touchY = 0, row = 0, battery = -1;
bool  click = false, tap = false, tapUp = false, newBest = false, fullPush = true, linkForGame = false, skipStick = false;
const char* pauseNote = "";
uint32_t pending = 0;                    // 還沒傳給 iPad 的事件


const uint16_t YEL = rgb(255, 218, 0), ORG = rgb(255, 72, 0), GRN = rgb(0, 255, 0), GRY = rgb(145, 145, 170), CYN = rgb(0, 218, 255), DRK = rgb(36, 36, 85);

float tiltX();
float tiltY();
void  publishState();
void  drawIcon(int g, int cx, int cy);

bool stickOn() { return joy.connected() && stickMap.valid(); }
bool onIpad()  { return cfg.ipad != 2 && cast.connected(); }
void go(Mode m) { mode = m; modeAt = millis(); fullPush = true; }
void saveCfg() { cfg.magic = CFG_MAGIC; prefs.putBytes("cfg", &cfg, sizeof(cfg)); }
// iPad 播放聲音時，Core2 不出聲
void beep(float f, uint32_t ms, int ch) { if (!cast.soundOn()) M5.Speaker.tone(f, ms, ch); }
void buzz(uint8_t p, uint32_t ms) { M5.Power.setVibration(p); vibUntil = millis() + ms; }
void txt(const char* s, int x, int y, float size, uint16_t c) { label(cv, s, x, y, size, c); }
void changeVol(int d) {
  cfg.vol = constrain((int)cfg.vol + d, 0, 10);
  M5.Speaker.setVolume(cfg.vol * 25);
  saveCfg();
  M5.Speaker.tone(880, 60, 0);
}
Trans gearsNow() { return stickOn() ? (Trans)cfg.gears : rally::T_AUTO; }
Record& recNow() { return rec[race.stage][race.assist ? 3 : (int)race.trans]; }
Record& recSel() { return rec[cfg.stage][cfg.help ? 3 : (int)gearsNow()]; }

// ---------------------------------------------------------------
//  賽車聲：另一個核心一直合成聲音，畫面變慢時聲音也不會斷
// ---------------------------------------------------------------
CarSound car;
volatile bool carOn = false;
static const int SND_LEN = 480;          // 一段 30 毫秒
int16_t sndBuf[3][SND_LEN];              // 1 段播放，1 段排隊，1 段正在寫

void soundTask(void*) {
  int k = 0;
  for (;;) {
    if (!carOn || M5.Speaker.isPlaying(1) >= 2) { vTaskDelay(pdMS_TO_TICKS(4)); continue; }
    car.render(sndBuf[k], SND_LEN);
    M5.Speaker.playRaw(sndBuf[k], SND_LEN, CarSound::RATE, false, 1, 1, false);
    k = (k + 1) % 3;
  }
}

void engineSound(bool on) {
  static int lastGear = 0;
  car.rev = race.rev;
  car.speed = race.v;
  car.throttle = race.throttle();
  car.limiter = race.limiter();
  car.skid = race.skidding();
  car.gravel = race.offroad();
  if (race.gear != lastGear) {
    if (race.gear > lastGear && lastGear > 0) car.upshifts = car.upshifts + 1;
    else if (race.gear > 0 && race.gear < lastGear) car.downshifts = car.downshifts + 1;
    lastGear = race.gear;
  }
  carOn = on && ENGINE_VOL > 0 && !cast.soundOn();
}

// ---------------------------------------------------------------
//  輸入：搖桿、傾斜、觸控合成 pad 和 rin
// ---------------------------------------------------------------
float tiltX() { return (tilt.axis == 0 ? tx : ty) * tilt.sign; }                 // 右邊低 = 正
float tiltY() { return (tilt.axis == 0 ? -ty : tx) * tilt.sign * -upSign; }      // 上面抬高 = 正
void  setNeutral() {
  if (tiltY() < -0.5f) upSign = -upSign;   // 拿著玩時，螢幕的上面一定比較高
  neutralX = tiltX(); neutralY = tiltY();
}
float tiltAmount(float s) {
  float m = (fabsf(s) - TILT_DEAD) / (TILT_FULL - TILT_DEAD);
  return m <= 0 ? 0 : (s > 0 ? 1.0f : -1.0f) * fminf(m, 1.0f);
}

void readInput() {
  static bool wasPressed = false, swiped = false, navHeld = false, flickHeld = false;
  static int seqHeld = 0, x0 = 0, y0 = 0;
  static uint32_t lastProbe = 0;
  // 沒有搖桿時，每 0.5 秒找一次
  if (joy.connected() || millis() - lastProbe > 500) { lastProbe = millis(); joy.read(); }
  float sx = 0, sy = 0;
  bool on = stickOn();
  if (on) stickMap.apply(joy.rawX, joy.rawY, sx, sy);
  bool pressed = on && joy.pressed;
  click = pressed && !wasPressed;
  wasPressed = pressed;

  float ax = 0, ay = 0, az = 0;
  M5.Imu.getAccel(&ax, &ay, &az);
  tx += (ax - tx) * 0.45f;
  ty += (ay - ty) * 0.45f;

  auto t = M5.Touch.getDetail();
  bool inside = t.y < SH;                      // 不含下方三顆觸控鍵
  tap = t.wasPressed() && inside;
  bool hold = t.isPressed() && inside;
  tapUp = false;
  Flick fl = F_NONE;
  if (t.wasPressed()) { x0 = t.x; y0 = t.y; swiped = !inside; }
  if (t.isPressed() && !swiped) {              // 手指還沒放開就算滑動，反應比較快
    int dx = t.x - x0, dy = t.y - y0;
    if (abs(dx) > SWIPE || abs(dy) > SWIPE) { swiped = true; fl = abs(dx) > abs(dy) ? (dx > 0 ? F_RIGHT : F_LEFT) : (dy > 0 ? F_DOWN : F_UP); }
  }
  if (t.wasReleased() && !swiped) { tapUp = true; touchX = x0; touchY = y0; }

  // 搖桿推一次
  float m = fmaxf(fabsf(sx), fabsf(sy));
  navX = navY = 0;
  if (m < 0.35f) navHeld = flickHeld = false;
  else if (m > 0.6f) {
    if (!navHeld) { navHeld = true; if (fabsf(sx) > fabsf(sy)) navX = sx > 0 ? 1 : -1; else navY = sy > 0 ? 1 : -1; }
    if (!flickHeld) { flickHeld = true; fl = fabsf(sx) > fabsf(sy) ? (sx > 0 ? F_RIGHT : F_LEFT) : (sy > 0 ? F_DOWN : F_UP); }
  }

  float steer = tiltAmount(tiltX() - neutralX);
  pad.joy = on;
  pad.x = on ? sx : steer;
  pad.y = on ? sy : tiltAmount(tiltY() - neutralY);
  pad.fire = hold || pressed;
  pad.tap = (cfg.sel == G_RUN ? tapUp : tap) || click;      // 跑酷要分辨點和滑，所以放開才算
  pad.flick = fl;

  rin.sx = sx; rin.sy = sy;
  rin.gate = rally::gateOf(sx, sy);
  rin.seq = 0;
  if (fabsf(sy) < 0.35f) seqHeld = 0;
  else if (!seqHeld && fabsf(sy) > 0.65f) { seqHeld = sy < 0 ? 1 : -1; rin.seq = seqHeld; }
  rin.steer = steer;
  rin.brake = hold;
}

// ---------------------------------------------------------------
//  共用的畫面
// ---------------------------------------------------------------
void header(const char* title) {
  cv.fillScreen(0);
  cv.fillRect(0, 0, SW, 26, DRK);
  label(cv, title, 8, 14, 2, YEL, middle_left);
  uint16_t j = stickOn() ? GRN : rgb(110, 110, 110), p = cast.connected() ? GRN : rgb(110, 110, 110);
  cv.fillCircle(226, 8, 4, j); cv.fillRect(225, 10, 3, 7, j); cv.fillRect(219, 17, 15, 4, j);         // 搖桿
  cv.drawRoundRect(246, 4, 22, 17, 3, p); cv.fillRect(249, 7, 16, 11, p);                               // iPad
  char b[8];
  if (battery >= 0) { snprintf(b, sizeof(b), "%d%%", battery); label(cv, b, SW - 6, 14, 1, GRY, middle_right); }
}
bool hit(int x, int y, int w, int h) { return tapUp && touchX >= x && touchX < x + w && touchY >= y && touchY < y + h; }
void rowBox(int i, const char* name, const char* value, bool on = true) {
  int y = 32 + i * 42;
  cv.fillRoundRect(6, y, 308, 38, 6, DRK);
  if (stickOn() && row == i) cv.drawRoundRect(6, y, 308, 38, 6, YEL);
  label(cv, name, 14, y + 20, 1, GRY, middle_left);
  uint16_t c = on ? TFT_WHITE : rgb(110, 110, 110);
  label(cv, value, 200, y + 20, 2, c);
  if (on) { cv.fillTriangle(100, y + 19, 110, y + 11, 110, y + 27, YEL); cv.fillTriangle(306, y + 19, 296, y + 11, 296, y + 27, YEL); }
}
// 點左邊 = 上一個，點右邊 = 下一個。搖桿左右也可以
int rowMove(int i) {
  if (hit(6, 32 + i * 42, 308, 38)) return touchX < 170 && touchX > 90 ? -1 : 1;
  return row == i ? navX : 0;
}
void button(const char* s, int y, bool sel) {
  cv.fillRoundRect(50, y, 220, 34, 8, YEL);
  if (sel) { cv.drawRoundRect(46, y - 4, 228, 42, 10, TFT_WHITE); cv.drawRoundRect(47, y - 3, 226, 40, 10, TFT_WHITE); }
  txt(s, 160, y + 18, 2, 0);
}
void moveRow(int n) { row = constrain(row + navY, 0, n - 1); if (navY) beep(660, 30, 0); }
int  cycle(int v, int d, int n) { beep(660, 40, 0); return (v + d + n) % n; }
void fmtTime(char* b, size_t n, float t) {
  if (t <= 0) snprintf(b, n, "-:--.--");
  else snprintf(b, n, "%d:%05.2f", (int)t / 60, fmodf(t, 60));
}
void drawMedal(int x, int y, int r, int m) {
  static const uint16_t C[] = {rgb(72, 72, 85), rgb(182, 110, 0), rgb(218, 218, 255), rgb(255, 218, 0)};
  cv.fillCircle(x, y, r, C[m]);
  cv.drawCircle(x, y, r - 3, 0);
}

// ---------------------------------------------------------------
//  開始遊戲
// ---------------------------------------------------------------
void startGame() {
  setNeutral();                              // 現在的角度 = 中間
  newBest = false;
  pending = 0;
  if (cfg.sel == G_RACE) {
    race.begin(cfg.stage, gearsNow(), cfg.help);
    for (int i = 0; i < NSPLIT; i++) race.bestSplits[i] = recNow().t[i];
  } else GAMES[cfg.sel]->begin(cfg.level[cfg.sel]);
  go(PLAY);
}
void askStart() {
  saveCfg();
  if (cfg.ipad == 1 && !cast.connected()) { linkForGame = true; go(LINK); }   // ON：先等 iPad
  else startGame();
}
void pauseGame(const char* why) { pauseNote = why; go(PAUSED); }

// ---------------------------------------------------------------
//  首頁：4 款遊戲
// ---------------------------------------------------------------
void menuTick() {
  header("CORE2 GAMES");
  static const uint16_t BG[] = {rgb(36, 72, 0), rgb(0, 0, 85), rgb(72, 145, 170), rgb(110, 36, 85)};
  if (navX) { cfg.sel ^= 1; beep(660, 30, 0); }
  if (navY) { cfg.sel ^= 2; beep(660, 30, 0); }
  bool open = click;
  for (int i = 0; i < NGAME; i++) {
    int x = 6 + (i & 1) * 157, y = 32 + (i >> 1) * 92;
    cv.fillRoundRect(x, y, 151, 86, 8, BG[i]);
    if (i == cfg.sel) { cv.drawRoundRect(x, y, 151, 86, 8, YEL); cv.drawRoundRect(x + 1, y + 1, 149, 84, 8, YEL); }
    drawIcon(i, x + 75, y + 34);
    txt(GNAME[i], x + 75, y + 72, 2, TFT_WHITE);
    if (hit(x, y, 151, 86)) { cfg.sel = i; open = true; }
  }
  txt("A: settings     B: volume -     C: volume +", 160, 228, 1, GRY);
  if (M5.BtnA.wasPressed()) { row = 0; go(SETTINGS); return; }
  if (open && millis() - modeAt > 200) { beep(880, 60, 0); row = cfg.sel == G_RACE ? 3 : 1; go(READY); }
}

void drawIcon(int g, int x, int y) {
  switch (g) {
    case G_RACE:
      cv.fillTriangle(x, y - 26, x - 44, y + 24, x + 44, y + 24, rgb(110, 110, 85));
      cv.fillRoundRect(x - 17, y, 34, 17, 4, rgb(0, 72, 255)); cv.fillRoundRect(x - 11, y - 9, 22, 12, 3, rgb(110, 182, 255));
      cv.fillRect(x - 16, y + 14, 8, 8, 0); cv.fillRect(x + 8, y + 14, 8, 8, 0); cv.fillRect(x - 15, y + 5, 6, 4, rgb(255, 0, 0)); cv.fillRect(x + 9, y + 5, 6, 4, rgb(255, 0, 0));
      break;
    case G_SPACE:
      for (int i = 0; i < 9; i++) cv.fillRect(x - 60 + (i * 41) % 120, y - 26 + (i * 23) % 50, 2, 2, TFT_WHITE);
      cv.fillCircle(x + 36, y - 10, 11, rgb(145, 110, 85));
      cv.fillTriangle(x - 26, y + 14, x + 26, y + 14, x, y - 2, rgb(110, 145, 170)); cv.fillTriangle(x - 8, y + 17, x + 8, y + 17, x, y - 24, TFT_WHITE);
      cv.fillCircle(x - 8, y + 20, 4, ORG); cv.fillCircle(x + 8, y + 20, 4, ORG);
      break;
    case G_SNOW:
      cv.fillCircle(x, y + 14, 15, TFT_WHITE); cv.fillCircle(x, y - 8, 11, TFT_WHITE);
      cv.fillRect(x - 11, y - 20, 22, 3, 0); cv.fillRect(x - 7, y - 30, 14, 11, 0);
      cv.fillCircle(x - 4, y - 9, 1, 0); cv.fillCircle(x + 4, y - 9, 1, 0); cv.fillTriangle(x, y - 7, x, y - 3, x + 10, y - 5, ORG);
      cv.fillCircle(x - 42, y - 2, 6, TFT_WHITE); cv.drawFastHLine(x - 64, y - 2, 14, TFT_WHITE);
      break;
    case G_RUN:
      cv.fillCircle(x + 6, y - 20, 7, rgb(255, 182, 170)); cv.fillRoundRect(x - 6, y - 12, 14, 20, 4, rgb(255, 36, 85));
      cv.fillTriangle(x - 4, y + 6, x + 4, y + 6, x - 18, y + 24, rgb(0, 110, 255)); cv.fillTriangle(x, y + 6, x + 8, y + 6, x + 18, y + 22, rgb(0, 110, 255));
      for (int i = 0; i < 3; i++) cv.drawFastHLine(x - 52, y - 10 + i * 11, 24, TFT_WHITE);
      cv.fillCircle(x + 44, y - 2, 7, YEL);
      break;
  }
}

// ---------------------------------------------------------------
//  選擇難度，然後開始
// ---------------------------------------------------------------
void readyTick() {
  int g = cfg.sel, n;
  char b[32], t[16];
  header(GNAME[g]);
  if (g == G_RACE) {
    n = 4;
    moveRow(n);
    rowBox(0, "STAGE", rally::stageInfo(cfg.stage).name);
    rowBox(1, "GEARS", GEARS[gearsNow()], stickOn());
    rowBox(2, "HELP", cfg.help ? "ON" : "OFF");
    int d;
    if ((d = rowMove(0))) cfg.stage = cycle(cfg.stage, d, NSTAGE);
    if ((d = rowMove(1))) { if (stickOn()) cfg.gears = cycle(cfg.gears, d, 3); else beep(150, 150, 0); }
    if ((d = rowMove(2))) cfg.help = cycle(cfg.help, d, 2);
    if (!stickOn()) txt("Connect Joystick2 to shift gears.", 160, 165, 1, GRY);
    else txt(cfg.help ? "HELP: brakes for you." : "Hold the screen: brake.", 160, 165, 1, GRY);
    float bt = recSel().t[NSPLIT - 1];
    const rally::StageInfo& s = rally::stageInfo(cfg.stage);
    fmtTime(t, sizeof(t), bt);
    snprintf(b, sizeof(b), "BEST %s", t);
    if (bt > 0) drawMedal(80, 225, 8, bt <= s.gold ? 3 : bt <= s.silver ? 2 : bt <= s.bronze ? 1 : 0);
    txt(b, 175, 225, 2, TFT_WHITE);
  } else {
    static const char* HOW[NGAME][2][2] = {{{"", ""}, {"", ""}},
      {{"Tilt Core2: fly.", "Hold the screen: fire."}, {"Stick: fly.", "Hold the screen or the stick: fire."}},
      {{"Tilt Core2: aim.", "Tap the screen: throw."}, {"Stick: aim.", "Press the stick: throw."}},
      {{"Swipe left or right: change lane.", "Swipe up or tap: jump.   Swipe down: slide."}, {"Stick left or right: change lane.", "Stick up: jump.   Stick down: slide."}}};
    n = 2;
    moveRow(n);
    rowBox(0, "LEVEL", LEVELS[cfg.level[g]]);
    if (int d = rowMove(0)) cfg.level[g] = cycle(cfg.level[g], d, 3);
    drawIcon(g, 160, 106);
    txt(HOW[g][stickOn()][0], 160, 146, 1, TFT_WHITE);
    txt(HOW[g][stickOn()][1], 160, 160, 1, TFT_WHITE);
    snprintf(b, sizeof(b), "BEST %lu", (unsigned long)best[g][cfg.level[g]]);
    txt(b, 160, 225, 2, TFT_WHITE);
  }
  button("START", 176, stickOn() && row == n - 1);
  if (M5.BtnA.wasPressed()) { saveCfg(); go(MENU); return; }
  if (millis() - modeAt > 200 && (click || hit(50, 172, 220, 42))) askStart();
}

// ---------------------------------------------------------------
//  設定：搖桿 3 步，傾斜 2 步
// ---------------------------------------------------------------
int  step = 0;
bool setupFailed = false;
StickMap trial;
float restX = 0, restY = 0;

void startSetup(int s) { step = s; setupFailed = false; go(SETUP); }

void setupTick() {
  static const char* L1[] = {"Release the stick.", "Hold the stick RIGHT.", "Hold the stick UP.", "Hold Core2 to play.", "Tilt Core2 RIGHT."};
  static const char* L2[] = {"", "", "", "Keep it level.", "Like a steering wheel."};
  header(step < 3 ? "JOYSTICK" : "TILT");
  char b[24];
  snprintf(b, sizeof(b), "STEP %d / %d", step < 3 ? step + 1 : step - 2, step < 3 ? 3 : 2);
  txt(b, 160, 52, 1, GRY);
  txt(L1[step], 160, 90, 2, TFT_WHITE);
  txt(L2[step], 160, 115, 2, TFT_WHITE);
  txt("Then tap the screen.", 160, 155, 2, YEL);
  if (setupFailed) txt("Not correct. Try again.", 160, 190, 2, ORG);
  txt("A: cancel", 160, 228, 1, GRY);
  if (M5.BtnA.wasPressed() || (step < 3 && !joy.connected())) { if (step < 3) skipStick = true; go(MENU); return; }
  if (!tap || millis() - modeAt < 400) return;
  M5.Speaker.tone(880, 60, 0);
  setupFailed = false;
  switch (step) {
    case 0: trial.cx = joy.rawX; trial.cy = joy.rawY; step++; break;
    case 1: trial.rx = joy.rawX - trial.cx; trial.ry = joy.rawY - trial.cy; step++; break;
    case 2:
      trial.ux = joy.rawX - trial.cx; trial.uy = joy.rawY - trial.cy;
      trial.magic = StickMap::MAGIC;
      if (!trial.valid()) { step = 0; setupFailed = true; break; }
      stickMap = trial;
      prefs.putBytes("stick", &stickMap, sizeof(stickMap));
      go(MENU);
      break;
    case 3: restX = tx; restY = ty; step++; break;
    case 4: {
      float dx = tx - restX, dy = ty - restY;
      if (fmaxf(fabsf(dx), fabsf(dy)) < 0.15f) { step = 3; setupFailed = true; break; }
      tilt.axis = fabsf(dx) >= fabsf(dy) ? 0 : 1;
      tilt.sign = (tilt.axis == 0 ? dx : dy) > 0 ? 1 : -1;
      tilt.magic = TILT_MAGIC;
      upSign = -1;
      prefs.putBytes("tilt", &tilt, sizeof(tilt));
      go(MENU);
      break;
    }
  }
}

void settingsTick() {
  header("SETTINGS");
  moveRow(4);
  rowBox(0, "IPAD SCREEN", IPADS[cfg.ipad]);
  rowBox(1, "IPAD", cast.connected() ? "CONNECTED" : "CONNECT", cfg.ipad != 2 && !cast.connected());
  rowBox(2, "JOYSTICK", !joy.connected() ? "NOT FOUND" : stickMap.valid() ? "OK - SET UP" : "SET UP", joy.connected());
  rowBox(3, "TILT", "SET UP");
  static const char* NOTE[] = {"AUTO: uses the iPad when it is connected.", "ON: waits for the iPad before a game.", "OFF: Wi-Fi is off. Plays on Core2."};
  txt(NOTE[cfg.ipad], 160, 210, 1, TFT_WHITE);
  txt("A: back", 160, 228, 1, GRY);
  if (int d = rowMove(0)) { cfg.ipad = cycle(cfg.ipad, d, 3); saveCfg(); }
  auto open = [](int i) { return hit(6, 32 + i * 42, 308, 38) || (row == i && (click || navX)); };
  bool leave = M5.BtnA.wasPressed();
  if (leave || open(1) || open(2) || open(3)) {
    if (cfg.ipad == 2 && cast.running()) {        // 重新啟動是關閉 Wi-Fi 最可靠的方法
      cv.fillScreen(0); txt("Wi-Fi OFF. Restarting...", 160, 120, 2, YEL); cv.pushSprite(0, 0);
      delay(700); ESP.restart();
    }
    if (cfg.ipad != 2) cast.begin();
  }
  if (leave) go(MENU);
  else if (open(1) && cfg.ipad != 2 && !cast.connected()) { linkForGame = false; go(LINK); }
  else if (open(2) && joy.connected()) startSetup(0);
  else if (open(3)) startSetup(3);
}

// ---------------------------------------------------------------
//  iPad 的連線方法
// ---------------------------------------------------------------
void linkTick() {
  if (cast.connected()) { M5.Speaker.tone(1319, 120, 0); go(linkForGame ? READY : MENU); return; }
  bool second = cast.devices() > 0;             // iPad 已經連上 Wi-Fi：顯示網址
  cv.fillScreen(0);
  cv.fillRect(8, 34, 164, 164, TFT_WHITE);
  if (second) cv.qrcode("http://192.168.4.1", 14, 40, 152, 3);
  else        cv.qrcode("WIFI:T:WPA;S:" CAST_SSID ";P:" CAST_PASS ";;", 14, 40, 152, 4);
  txt(second ? "2. OPEN THE GAME" : "1. CONNECT WI-FI", 160, 16, 2, YEL);
  txt("Scan with the", 246, 50, 1, TFT_WHITE);
  txt("iPad camera.", 246, 64, 1, TFT_WHITE);
  if (second) {
    txt("Or open Safari:", 246, 100, 1, GRY);
    txt("192.168.4.1", 246, 120, 2, TFT_WHITE);
  } else {
    txt("Or select Wi-Fi:", 246, 96, 1, GRY);
    txt(CAST_SSID, 246, 114, 2, TFT_WHITE);
    txt("Password:", 246, 142, 1, GRY);
    txt(CAST_PASS, 246, 160, 2, TFT_WHITE);
  }
  txt(linkForGame ? "Tap the screen: play on Core2" : "A: back", 160, 220, linkForGame ? 1.5f : 1, linkForGame ? CYN : GRY);
  if (M5.BtnA.wasPressed()) go(linkForGame ? READY : MENU);
  else if (linkForGame && (tap || click) && millis() - modeAt > 400) startGame();
}

// ---------------------------------------------------------------
//  遊戲的聲音、震動和燈
// ---------------------------------------------------------------
void raceEvents(uint32_t e) {
  using namespace rally;
  if (e & EV_LIGHT)  beep(440, 150, 0);
  if (e & EV_GO)     { beep(880, 400, 0); buzz(180, 150); }
  // 路書：左彎是低音，右彎是高音
  if (e & (EV_NOTE_L | EV_NOTE_R)) beep(e & EV_NOTE_L ? 740 : 1480, 90, 2);
  if (e & EV_SPLIT)  beep(1760, 120, 0);
  if (e & EV_FINISH) { beep(1047, 500, 0); buzz(200, 300); }
  if (e & (EV_OVERREV | EV_BLOWN)) { beep(90, 350, 0); buzz(255, 350); }
  else if (e & EV_FALSE)   beep(150, 400, 0);
  else if (e & EV_PERFECT) { beep(1319, 110, 0); buzz(220, 90); }
  else if ((e & EV_SHIFT) && race.trans != T_AUTO) buzz(150, 45);
  if (vibUntil == 0) {       // 路面和紅線的震動
    if (race.offroad() && race.v > 4) buzz(140, 60);
    else if (race.limiter()) buzz(110, 40);
  }
}
void gameEvents(uint32_t e) {
  if (e & Game::SHOOT)   beep(cfg.sel == G_SNOW ? 520 : 1400, 25, 2);
  if (e & Game::JUMP)    beep(620, 60, 2);
  if (e & Game::SLIDE)   beep(300, 60, 2);
  if (e & Game::HIT)     beep(330, 40, 0);
  if (e & Game::PICK)    beep(1760, 40, 0);
  if (e & Game::KILL)    beep(220, 80, 0);
  if (e & Game::BIGKILL) { beep(110, 250, 0); buzz(200, 120); }
  if (e & Game::WARN)    beep(980, 60, 0);
  if (e & Game::POWER)   beep(2093, 160, 0);
  if (e & Game::LEVEL)   beep(1319, 220, 0);
  if (e & Game::BOSS)    { beep(196, 500, 0); buzz(160, 300); }
  if (e & Game::HURT)    { beep(90, 260, 0); buzz(255, 220); }
  if (e & Game::OVER)    { beep(131, 700, 0); buzz(255, 450); }
}
// 搖桿的燈。賽車時是換檔提示燈
void updateLed() {
  if (!joy.connected()) return;
  if (mode != PLAY) { joy.led(0x000018); return; }
  if (cfg.sel != G_RACE) { int l = GAMES[cfg.sel]->life(); joy.led(l > 60 ? 0x001800 : l > 30 ? 0x302000 : 0x400000); return; }
  if (race.phase == Race::COUNTDOWN) joy.led(0x300000);
  else if (race.trans == rally::T_AUTO) joy.led(0x001800);
  else if (race.sweet()) joy.led(0x0040A0);                 // 藍：現在換檔
  else if (race.limiter()) joy.led((millis() / 80) % 2 ? 0x900000 : 0);
  else if (race.rev > 0.6f) joy.led(0x302000);
  else joy.led(0x001800);
}

// ---------------------------------------------------------------
//  進行遊戲
// ---------------------------------------------------------------
// iPad 顯示遊戲時，Core2 是手把。只更新中間，速度比較快
static const int DASH_Y = 60, DASH_H = 100;
void drawDash() {
  char b[16];
  cv.fillScreen(0);
  txt("Look at the iPad.", 160, 24, 2, GRY);
  txt("A: pause", 160, 226, 1, GRY);
  if (cfg.sel == G_RACE) {
    txt("Hold the screen: BRAKE", 160, 200, 2, GRY);
    uint16_t c = race.sweet() && race.trans != rally::T_AUTO ? CYN : (race.limiter() ? ORG : TFT_WHITE);
    if (race.gear) snprintf(b, sizeof(b), "%d", race.gear); else snprintf(b, sizeof(b), "N");
    txt(b, 160, 98, 9, c);
    if (rin.brake) { cv.fillRect(0, 60, 40, 70, rgb(255, 0, 0)); cv.fillRect(280, 60, 40, 70, rgb(255, 0, 0)); }
    cv.drawRect(20, 142, 280, 14, GRY);
    cv.fillRect(22, 144, 276 * clampf(race.rev, 0, 1), 10, c);
  } else {
    Game& g = *GAMES[cfg.sel];
    static const char* HINT[NGAME] = {"", "Hold: FIRE", "Tap: THROW", "SWIPE"};
    txt(HINT[cfg.sel], 160, 200, 2, GRY);
    snprintf(b, sizeof(b), "%lu", (unsigned long)g.score);
    txt(b, 160, 98, 6, TFT_WHITE);
    cv.drawRect(20, 142, 280, 14, GRY);
    cv.fillRect(22, 144, 276 * g.life() / 100, 10, g.life() > 30 ? GRN : ORG);
  }
}
void drawGame() { if (cfg.sel == G_RACE) race.draw(cv); else GAMES[cfg.sel]->draw(cv); }

void playTick(float dt) {
  if (M5.BtnA.wasPressed()) { pauseGame(""); return; }
  if (cfg.sel == G_RACE) {
    // 倒數時，方向盤的中間慢慢跟著手
    if (race.phase == Race::COUNTDOWN) neutralX += (tiltX() - neutralX) * 0.05f;
    race.events = 0;
    race.update(rin, dt);
    raceEvents(race.events);
    pending |= race.events;
    if (race.events & rally::EV_FINISH) {
      Record& r = recNow();
      newBest = r.t[NSPLIT - 1] <= 0 || race.time < r.t[NSPLIT - 1];
      if (newBest) {
        for (int i = 0; i < NSPLIT; i++) r.t[i] = race.splits[i];
        prefs.putBytes("rec2", rec, sizeof(rec));
      }
      go(RESULT);
    }
  } else {
    Game& g = *GAMES[cfg.sel];
    g.events = 0;
    g.update(pad, dt);
    gameEvents(g.events);
    pending |= g.events;
    if (g.over) {
      uint32_t& b = best[cfg.sel][cfg.level[cfg.sel]];
      newBest = g.score > b;
      if (newBest) { b = g.score; prefs.putBytes("best", best, sizeof(best)); }
      go(RESULT);
    }
  }
  if (onIpad()) drawDash(); else drawGame();
}

void resultTick(float dt) {
  char b[40], t[16];
  if (cfg.sel == G_RACE) race.update(rin, dt);
  if (onIpad()) cv.fillScreen(0); else drawGame();
  cv.fillRoundRect(34, 46, 252, 154, 10, 0);
  cv.drawRoundRect(34, 46, 252, 154, 10, TFT_WHITE);
  if (cfg.sel == G_RACE) {
    int m = race.medal();
    static const char* NAMES[] = {"FINISH", "BRONZE", "SILVER", "GOLD"};
    drawMedal(66, 76, 16, m);
    txt(NAMES[m], 175, 76, 3, TFT_WHITE);
    fmtTime(t, sizeof(t), race.time);
    txt(t, 160, 112, 3, YEL);
    if (!newBest) { snprintf(b, sizeof(b), "%+.2f s", race.time - recNow().t[NSPLIT - 1]); txt(b, 160, 144, 2, ORG); }
  } else {
    txt("GAME OVER", 160, 76, 3, TFT_WHITE);
    snprintf(b, sizeof(b), "%lu", (unsigned long)GAMES[cfg.sel]->score);
    txt(b, 160, 112, 4, YEL);
    if (!newBest) { snprintf(b, sizeof(b), "BEST %lu", (unsigned long)best[cfg.sel][cfg.level[cfg.sel]]); txt(b, 160, 144, 2, GRY); }
  }
  if (newBest) txt("NEW BEST!", 160, 144, 2, GRN);
  if (millis() - modeAt < 1000) return;       // 防止誤觸
  txt("Tap: again        A: back", 160, 180, 1, TFT_WHITE);
  if (tap || click) startGame();
  else if (M5.BtnA.wasPressed()) go(READY);
}

void pausedTick() {
  if (onIpad()) cv.fillScreen(0); else drawGame();
  cv.fillRoundRect(40, 65, 240, 115, 10, 0);
  cv.drawRoundRect(40, 65, 240, 115, 10, TFT_WHITE);
  txt("PAUSED", 160, 90, 3, TFT_WHITE);
  txt(pauseNote, 160, 116, 1, ORG);
  txt("Tap the screen: continue", 160, 140, 1, TFT_WHITE);
  txt("A: quit", 160, 158, 1, TFT_WHITE);
  if ((tap || click) && millis() - modeAt > 300) { setNeutral(); go(PLAY); }
  else if (M5.BtnA.wasPressed()) go(READY);
}

// ---------------------------------------------------------------
//  傳資料給 iPad
// ---------------------------------------------------------------
void publishState() {
  static char js[CAST_MAX];
  static uint32_t lastMs = 0;
  bool inGame = mode == PLAY || mode == PAUSED || mode == RESULT;
  if (!cast.connected()) { pending = 0; return; }
  if (millis() - lastMs < (mode == PLAY ? 22 : 60)) return;
  lastMs = millis();
  bool ok;
  if (inGame && cfg.sel == G_RACE) {
    CastView v;
    v.mode = mode; v.stage = race.stage; v.joy = stickOn(); v.assist = race.assist;
    v.best = recNow().t[NSPLIT - 1]; v.newBest = newBest; v.vol = cfg.vol; v.events = pending;
    ok = castJson(js, sizeof(js), race, rin, v);
  } else {
    JsonOut j(js, sizeof(js));
    int g = cfg.sel;
    j.add("{\"gm\":%d,\"m\":%d,\"jy\":%d,\"vo\":%d,\"ms\":%lu,\"ev\":%lu,", g, (int)mode, stickOn(), cfg.vol, (unsigned long)millis(), (unsigned long)(inGame ? pending : 0));
    if (g == G_RACE) j.add("\"st\":%d,\"h\":%d,\"as\":%d,\"b\":%.2f,", cfg.stage, gearView(gearsNow()), cfg.help, recSel().t[NSPLIT - 1]);
    else j.add("\"lv\":%d,\"b\":%lu,\"nb\":%d,", cfg.level[g], (unsigned long)best[g][cfg.level[g]], newBest);
    j.add("\"q\":%d", step + (setupFailed ? 10 : 0));
    if (inGame) {
      j.add(",\"sc\":%lu,\"lf\":%d,\"g\":", (unsigned long)GAMES[g]->score, GAMES[g]->life());
      if (j.ok) { int n = GAMES[g]->json(js + j.len, sizeof(js) - j.len); if (n < 0) j.ok = false; else j.len += n; }
    }
    j.add("}");
    ok = j.done() > 0;
  }
  if (ok && cast.publish(js) && inGame) pending = 0;
}

// ---------------------------------------------------------------
void setup() {
  auto c = M5.config();
  M5.begin(c);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(1);
  randomSeed(esp_random());
  srand(esp_random());

  stickMap = StickMap();
  if (prefs.begin("swarm", true)) {          // 使用 SWARM 的搖桿設定，不用再做一次
    if (prefs.getBytesLength("stick") == sizeof(stickMap)) prefs.getBytes("stick", &stickMap, sizeof(stickMap));
    prefs.end();
  }
  prefs.begin("rally", false);               // 使用 SHIFT RALLY 的設定
  if (prefs.getBytesLength("stick") == sizeof(stickMap)) prefs.getBytes("stick", &stickMap, sizeof(stickMap));
  TiltMap tm;
  if (prefs.getBytesLength("tilt") == sizeof(tm) && prefs.getBytes("tilt", &tm, sizeof(tm)) && tm.magic == TILT_MAGIC) tilt = tm;
  if (prefs.getBytesLength("rec2") == sizeof(rec)) prefs.getBytes("rec2", rec, sizeof(rec));
  if (prefs.getBytesLength("best") == sizeof(best)) prefs.getBytes("best", best, sizeof(best));
  Saved sv;
  if (prefs.getBytesLength("cfg") == sizeof(sv) && prefs.getBytes("cfg", &sv, sizeof(sv)) && sv.magic == CFG_MAGIC) cfg = sv;
  M5.Speaker.setVolume(cfg.vol * 25);
  M5.Speaker.setChannelVolume(1, ENGINE_VOL);
  car.init();
  xTaskCreatePinnedToCore(soundTask, "car", 4096, nullptr, 2, nullptr, 0);

  cv.setColorDepth(8);
  cv.setPsram(false);
  if (!cv.createSprite(SW, SH)) {
    cv.setPsram(true);
    cv.createSprite(SW, SH);
  }
  joy.begin();
  for (int i = 0; i < 4; i++) { joy.read(); delay(10); }
  if (cfg.ipad != 2) cast.begin();
  Serial.printf("CORE2 GAMES  joystick:%d  ipad:%s  free heap:%u\n", joy.connected(), IPADS[cfg.ipad], (unsigned)ESP.getFreeHeap());
  lastUs = micros();
}

// 搖桿和 iPad 隨時可以接上或拿掉
void watchDevices() {
  static bool hadStick = false, hadIpad = false;
  static uint32_t batAt = 0;
  if (battery < 0 || millis() - batAt > 5000) { batAt = millis(); battery = M5.Power.getBatteryLevel(); }
  bool s = joy.connected(), p = onIpad();
  if (s != hadStick) {
    hadStick = s;
    beep(s ? 1319 : 330, 100, 0);
    if (!s) {
      skipStick = false;
      if (mode == PLAY) {
        if (cfg.sel == G_RACE) race.trans = rally::T_AUTO;    // 沒有搖桿也能跑完
        pauseGame("The joystick is not connected.");
      }
    }
  }
  if (s && !stickMap.valid() && !skipStick && mode == MENU) startSetup(0);    // 新的搖桿：先學方向
  if (p != hadIpad) {
    hadIpad = p; fullPush = true;
    if (mode == PLAY) pauseGame(p ? "Now on the iPad." : "Now on Core2.");
  }
}

void loop() {
  M5.update();
  uint32_t now = micros();
  float dt = (now - lastUs) / 1e6f;
  lastUs = now;
  if (dt > 0.06f) dt = 0.06f;

  readInput();
  watchDevices();
  if (vibUntil && (int32_t)(millis() - vibUntil) >= 0) { M5.Power.setVibration(0); vibUntil = 0; }
  if (M5.BtnB.wasPressed()) changeVol(-1);
  if (M5.BtnC.wasPressed()) changeVol(+1);

  switch (mode) {
    case MENU:     menuTick(); break;
    case SETUP:    setupTick(); break;
    case PLAY:     playTick(dt); break;
    case PAUSED:   pausedTick(); break;
    case RESULT:   resultTick(dt); break;
    case LINK:     linkTick(); break;
    case READY:    readyTick(); break;
    case SETTINGS: settingsTick(); break;
  }
  engineSound(mode == PLAY && cfg.sel == G_RACE);
  updateLed();
  publishState();

  if (mode == PLAY && onIpad() && !fullPush) {
    M5.Display.setClipRect(0, DASH_Y, SW, DASH_H);
    cv.pushSprite(0, 0);
    M5.Display.clearClipRect();
  } else {
    cv.pushSprite(0, 0);
    fullPush = false;
  }
  delay(1);
}
