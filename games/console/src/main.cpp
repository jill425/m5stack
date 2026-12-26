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

M5Canvas cv(&M5.Display);               // 遊戲的畫面：256 色，速度快
M5Canvas ui(&M5.Display);               // 選單的畫面：65536 色，有平滑的字和圖片
M5Canvas bg(&ui);                       // 選單的背景圖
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
const char* const GNAME[NGAME] = {"打檔賽車", "太空射擊", "打雪人", "無限跑酷"};
const char* const LEVELS[] = {"簡單", "普通", "困難"};
const char* const GEARS[] = {"H 型 1 到 6 檔", "上推下推", "自動換檔"};
const char* const IPADS[] = {"自動", "開", "關"};
const char* const STAGES[] = {"森林", "沙漠", "雪地", "夜晚"};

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
//  選單的畫面：背景圖和字型在 assets/，由 tools/ui_art/build.py 產生
// ---------------------------------------------------------------
#define ASSET(name) \
  extern const uint8_t name##_a[] asm("_binary_assets_" #name "_start"); \
  extern const uint8_t name##_b[] asm("_binary_assets_" #name "_end");
ASSET(menu_jpg) ASSET(race_jpg) ASSET(space_jpg) ASSET(snow_jpg) ASSET(run_jpg) ASSET(settings_jpg) ASSET(plain_jpg)
ASSET(font13_vlw) ASSET(font18_vlw) ASSET(font28_vlw) ASSET(font64_vlw) ASSET(sprites_bin)
struct Asset { const uint8_t *a, *b; };
enum Back { B_RACE, B_SPACE, B_SNOW, B_RUN, B_MENU, B_SETTINGS, B_PLAIN };
const Asset BACKS[] = {{race_jpg_a, race_jpg_b}, {space_jpg_a, space_jpg_b}, {snow_jpg_a, snow_jpg_b}, {run_jpg_a, run_jpg_b},
                       {menu_jpg_a, menu_jpg_b}, {settings_jpg_a, settings_jpg_b}, {plain_jpg_a, plain_jpg_b}};
const Asset FONT_DATA[] = {{font13_vlw_a, font13_vlw_b}, {font18_vlw_a, font18_vlw_b}, {font28_vlw_a, font28_vlw_b}, {font64_vlw_a, font64_vlw_b}};
enum FontSize { S13, S18, S28, S64 };       // S64 只有數字
lgfx::PointerWrapper fontSrc[4];
lgfx::VLWfont smooth[4];
const uint16_t DIM = rgb(170, 182, 215), INK = rgb(16, 18, 32);

void setupUi() {
  ui.setColorDepth(16); ui.setPsram(true); ui.createSprite(SW, SH);
  bg.setColorDepth(16); bg.setPsram(true); bg.createSprite(SW, SH);
  for (int i = 0; i < 4; i++) { fontSrc[i].set(FONT_DATA[i].a, FONT_DATA[i].b - FONT_DATA[i].a); smooth[i].loadFont(&fontSrc[i]); if (i < 3) gameFont(i) = &smooth[i]; }
}
// 平滑的字。畫完要換回內建字型，遊戲的畫面才不會變
void say(M5Canvas& g, const char* s, int x, int y, FontSize f, uint16_t c, textdatum_t d = middle_center) {
  g.setFont(&smooth[f]); g.setTextDatum(d); g.setTextSize(1); g.setTextColor(c);
  g.drawString(s, x, y);
  g.setFont(&fonts::Font0);
}
void say(const char* s, int x, int y, FontSize f, uint16_t c, textdatum_t d = middle_center) { say(ui, s, x, y, f, c, d); }
uint16_t mix(uint16_t a, uint16_t b, float k) {
  int r = (a >> 11) + ((b >> 11) - (a >> 11)) * k, g = ((a >> 5) & 63) + (((b >> 5) & 63) - ((a >> 5) & 63)) * k, l = (a & 31) + ((b & 31) - (a & 31)) * k;
  return r << 11 | g << 5 | l;
}
// 平滑的圓角外框
void frameBox(int x, int y, int w, int h, int r, int t, uint16_t c) {
  ui.fillRect(x + r, y, w - 2 * r, t, c); ui.fillRect(x + r, y + h - t, w - 2 * r, t, c);
  ui.fillRect(x, y + r, t, h - 2 * r, c); ui.fillRect(x + w - t, y + r, t, h - 2 * r, c);
  for (int j = 0; j < r; j++) for (int i = 0; i < r; i++) {
    float d = sqrtf((r - i - 0.5f) * (r - i - 0.5f) + (r - j - 0.5f) * (r - j - 0.5f));
    float k = clampf(r - d + 0.5f, 0, 1) * clampf(d - (r - t) + 0.5f, 0, 1);
    if (k <= 0) continue;
    const int px[] = {x + i, x + w - 1 - i}, py[] = {y + j, y + h - 1 - j};
    for (int a : px) for (int b : py) ui.drawPixel(a, b, mix(ui.readPixel(a, b), c, k));
  }
}
void arrow(int x, int y, int dir, uint16_t c) { ui.drawWideLine(x - 3 * dir, y - 6, x + 3 * dir, y, 1.6f, c); ui.drawWideLine(x + 3 * dir, y, x - 3 * dir, y + 6, 1.6f, c); }

void header(const char* title, Back back) {
  static int shown = -1;
  if (shown != back) { shown = back; bg.drawJpg(BACKS[back].a, BACKS[back].b - BACKS[back].a, 0, 0); }
  bg.pushSprite(0, 0);
  say(title, 10, 15, S18, TFT_WHITE, middle_left);
  uint16_t j = stickOn() ? rgb(60, 230, 120) : rgb(90, 98, 130), p = cast.connected() ? rgb(60, 230, 120) : rgb(90, 98, 130);
  ui.fillSmoothCircle(222, 9, 4, j); ui.fillRect(221, 11, 3, 6, j); ui.fillSmoothRoundRect(214, 17, 17, 5, 2, j);                                // 搖桿
  ui.fillSmoothRoundRect(241, 5, 23, 17, 3, p); ui.fillRect(244, 8, 17, 11, rgb(16, 20, 44)); ui.fillRect(262, 11, 1, 5, rgb(16, 20, 44));   // iPad
  if (battery >= 0) {
    char b[8]; snprintf(b, sizeof(b), "%d%%", battery);
    say(b, SW - 8, 14, S13, battery > 15 ? DIM : ORG, middle_right);
  }
}
// 說明文字，位置對齊下方的 3 顆觸控鍵
void keys(const char* a, const char* b = "B 小聲", const char* c = "C 大聲") { say(a, 54, 228, S13, DIM); say(b, 160, 228, S13, DIM); say(c, 266, 228, S13, DIM); }
bool hit(int x, int y, int w, int h) { return tapUp && touchX >= x && touchX < x + w && touchY >= y && touchY < y + h; }
void rowBox(int i, const char* name, const char* value, bool on = true, bool arrows = true) {
  int y = 32 + i * 42;
  if (stickOn() && row == i) frameBox(6, y, 308, 38, 10, 2, YEL);
  say(name, 18, y + 19, S13, DIM, middle_left);
  say(value, 200, y + 19, S18, on ? TFT_WHITE : rgb(110, 118, 145));
  if (on) { if (arrows) arrow(106, y + 19, -1, YEL); arrow(298, y + 19, 1, YEL); }
}
// 點左邊 = 上一個，點右邊 = 下一個。搖桿左右也可以
int rowMove(int i) {
  if (hit(6, 32 + i * 42, 308, 38)) return touchX < 170 && touchX > 90 ? -1 : 1;
  return row == i ? navX : 0;
}
void button(const char* s, int y, bool sel) {
  ui.fillSmoothRoundRect(60, y, 200, 34, 17, YEL);
  if (sel) frameBox(56, y - 4, 208, 42, 20, 2, TFT_WHITE);
  say(s, 160, y + 17, S18, INK);
}
void moveRow(int n) { row = constrain(row + navY, 0, n - 1); if (navY) beep(660, 30, 0); }
int  cycle(int v, int d, int n) { beep(660, 40, 0); return (v + d + n) % n; }
void fmtTime(char* b, size_t n, float t) {
  if (t <= 0) snprintf(b, n, "-:--.--");
  else snprintf(b, n, "%d:%05.2f", (int)t / 60, fmodf(t, 60));
}
void drawMedal(M5Canvas& g, int x, int y, int r, int m) {
  static const uint16_t C[] = {rgb(72, 72, 85), rgb(205, 127, 50), rgb(205, 212, 228), rgb(255, 200, 30)};
  g.fillSmoothCircle(x, y, r, C[m]);
  g.fillSmoothCircle(x, y, r * 2 / 3, mix(C[m], TFT_WHITE, 0.45f));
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
  header("CORE2 遊戲", B_MENU);
  if (navX) { cfg.sel ^= 1; beep(660, 30, 0); }
  if (navY) { cfg.sel ^= 2; beep(660, 30, 0); }
  bool open = click;
  for (int i = 0; i < NGAME; i++) {
    int x = 6 + (i & 1) * 157, y = 32 + (i >> 1) * 92;
    if (hit(x, y, 151, 86)) { cfg.sel = i; open = true; }
    say(GNAME[i], x + 12, y + 71, S18, TFT_WHITE, middle_left);
    if (i == cfg.sel) frameBox(x, y, 151, 86, 10, 3, YEL);
  }
  keys("A 設定");
  if (M5.BtnA.wasPressed()) { row = 0; go(SETTINGS); return; }
  if (open && millis() - modeAt > 200) { beep(880, 60, 0); row = cfg.sel == G_RACE ? 3 : 1; go(READY); }
}

// ---------------------------------------------------------------
//  選擇難度，然後開始
// ---------------------------------------------------------------
void readyTick() {
  int g = cfg.sel, n;
  char b[48], t[16];
  header(GNAME[g], (Back)g);
  if (g == G_RACE) {
    n = 4;
    moveRow(n);
    rowBox(0, "賽道", STAGES[cfg.stage]);
    rowBox(1, "換檔", GEARS[gearsNow()], stickOn());
    rowBox(2, "輔助", cfg.help ? "開" : "關");
    int d;
    if ((d = rowMove(0))) cfg.stage = cycle(cfg.stage, d, NSTAGE);
    if ((d = rowMove(1))) { if (stickOn()) cfg.gears = cycle(cfg.gears, d, 3); else beep(150, 150, 0); }
    if ((d = rowMove(2))) cfg.help = cycle(cfg.help, d, 2);
    say(!stickOn() ? "接上搖桿，就可以自己打檔" : cfg.help ? "輔助會幫你煞車" : "按住螢幕：煞車", 160, 166, S13, TFT_WHITE);
    float bt = recSel().t[NSPLIT - 1];
    const rally::StageInfo& s = rally::stageInfo(cfg.stage);
    fmtTime(t, sizeof(t), bt);
    snprintf(b, sizeof(b), "最佳 %s", t);
    if (bt > 0) drawMedal(ui, 100, 227, 7, bt <= s.gold ? 3 : bt <= s.silver ? 2 : bt <= s.bronze ? 1 : 0);
  } else {
    static const char* HOW[NGAME][2][2] = {{{"", ""}, {"", ""}},
      {{"傾斜 Core2：飛行", "按住螢幕：射擊"}, {"搖桿：飛行", "按住螢幕或搖桿：射擊"}},
      {{"傾斜 Core2：瞄準", "點螢幕：丟雪球"}, {"搖桿：瞄準", "按下搖桿：丟雪球"}},
      {{"左右滑：換跑道", "上滑：跳    下滑：滑行"}, {"搖桿左右：換跑道", "搖桿上：跳    下：滑行"}}};
    n = 2;
    moveRow(n);
    rowBox(0, "難度", LEVELS[cfg.level[g]]);
    if (int d = rowMove(0)) cfg.level[g] = cycle(cfg.level[g], d, 3);
    say(HOW[g][stickOn()][0], 160, 143, S13, TFT_WHITE);
    say(HOW[g][stickOn()][1], 160, 161, S13, TFT_WHITE);
    snprintf(b, sizeof(b), "最高分 %lu", (unsigned long)best[g][cfg.level[g]]);
  }
  say(b, 166, 227, S13, TFT_WHITE);
  say("A 返回", 40, 227, S13, DIM);
  button("開始", 179, stickOn() && row == n - 1);
  if (M5.BtnA.wasPressed()) { saveCfg(); go(MENU); return; }
  if (millis() - modeAt > 200 && (click || hit(50, 174, 220, 42))) askStart();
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
  static const char* L1[] = {"放開搖桿", "搖桿推到右邊，不要放開", "搖桿推到上面，不要放開", "拿好 Core2，保持水平", "把 Core2 向右轉"};
  static const char* L2[] = {"", "", "", "用玩遊戲的方式拿", "像轉方向盤一樣"};
  header(step < 3 ? "設定搖桿" : "設定傾斜", B_PLAIN);
  char b[24];
  snprintf(b, sizeof(b), "第 %d 步，共 %d 步", step < 3 ? step + 1 : step - 2, step < 3 ? 3 : 2);
  say(b, 160, 56, S13, DIM);
  say(L1[step], 160, 92, S18, TFT_WHITE);
  say(L2[step], 160, 120, S13, TFT_WHITE);
  say("然後點螢幕", 160, 154, S18, YEL);
  if (setupFailed) say("方向不正確，請再做一次", 160, 188, S13, ORG);
  keys("A 取消");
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
  header("設定", B_SETTINGS);
  moveRow(4);
  rowBox(0, "iPad 畫面", IPADS[cfg.ipad]);
  rowBox(1, "iPad 連線", cast.connected() ? "已連線" : "連接 iPad", cfg.ipad != 2 && !cast.connected(), false);
  rowBox(2, "搖桿", !joy.connected() ? "沒有連接" : stickMap.valid() ? "重新設定" : "開始設定", joy.connected(), false);
  rowBox(3, "傾斜方向", "重新設定", true, false);
  static const char* NOTE[] = {"自動：iPad 連上時，用 iPad 的畫面", "開：遊戲開始前，先等 iPad", "關：關閉 Wi-Fi，只用 Core2"};
  say(NOTE[cfg.ipad], 160, 209, S13, TFT_WHITE);
  keys("A 返回");
  if (int d = rowMove(0)) { cfg.ipad = cycle(cfg.ipad, d, 3); saveCfg(); }
  auto open = [](int i) { return hit(6, 32 + i * 42, 308, 38) || (row == i && (click || navX)); };
  bool leave = M5.BtnA.wasPressed();
  if (leave || open(1) || open(2) || open(3)) {
    if (cfg.ipad == 2 && cast.running()) {        // 重新啟動是關閉 Wi-Fi 最可靠的方法
      header("設定", B_PLAIN); say("關閉 Wi-Fi，重新啟動", 160, 120, S18, YEL); ui.pushSprite(0, 0);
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
  header(second ? "2  打開遊戲" : "1  連接 Wi-Fi", B_PLAIN);
  ui.fillSmoothRoundRect(8, 34, 168, 168, 8, TFT_WHITE);
  if (second) ui.qrcode("http://192.168.4.1", 16, 42, 152, 3);
  else        ui.qrcode("WIFI:T:WPA;S:" CAST_SSID ";P:" CAST_PASS ";;", 16, 42, 152, 4);
  say("用 iPad 的相機掃描", 248, 52, S13, TFT_WHITE);
  if (second) {
    say("或打開 Safari：", 248, 98, S13, DIM);
    say("192.168.4.1", 248, 122, S18, TFT_WHITE);
  } else {
    say("或選擇 Wi-Fi：", 248, 88, S13, DIM);
    say(CAST_SSID, 248, 110, S18, TFT_WHITE);
    say("密碼：", 248, 142, S13, DIM);
    say(CAST_PASS, 248, 164, S18, TFT_WHITE);
  }
  if (linkForGame) say("點螢幕：直接用 Core2 玩", 160, 224, S18, YEL); else keys("A 返回");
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
  say(cv, "請看 iPad", 160, 28, S18, GRY);
  say(cv, "A 暫停", 54, 228, S13, GRY);
  if (cfg.sel == G_RACE) {
    say(cv, "按住螢幕：煞車", 160, 192, S18, GRY);
    uint16_t c = race.sweet() && race.trans != rally::T_AUTO ? CYN : (race.limiter() ? ORG : TFT_WHITE);
    if (race.gear) snprintf(b, sizeof(b), "%d", race.gear); else snprintf(b, sizeof(b), "N");
    say(cv, b, 160, 96, S64, c);
    if (rin.brake) { cv.fillRect(0, 60, 40, 70, rgb(255, 0, 0)); cv.fillRect(280, 60, 40, 70, rgb(255, 0, 0)); }
    cv.drawRect(20, 142, 280, 14, GRY);
    cv.fillRect(22, 144, 276 * clampf(race.rev, 0, 1), 10, c);
  } else {
    Game& g = *GAMES[cfg.sel];
    static const char* HINT[NGAME] = {"", "按住：射擊", "點一下：丟雪球", "在這裡滑動"};
    say(cv, HINT[cfg.sel], 160, 192, S18, GRY);
    snprintf(b, sizeof(b), "%lu", (unsigned long)g.score);
    say(cv, b, 160, 96, S64, TFT_WHITE);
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
  art::veil(0, 110);
  art::panel(34, 46, 252, 154, 16, HUD_INK, 235);
  if (cfg.sel == G_RACE) {
    int m = race.medal();
    static const char* NAMES[] = {"完成", "銅牌", "銀牌", "金牌"};
    drawMedal(cv, 66, 76, 16, m);
    say(cv, NAMES[m], 175, 76, S28, TFT_WHITE);
    fmtTime(t, sizeof(t), race.time);
    say(cv, t, 160, 112, S28, YEL);
    if (!newBest) { snprintf(b, sizeof(b), "慢 %.2f 秒", race.time - recNow().t[NSPLIT - 1]); say(cv, b, 160, 144, S18, ORG); }
  } else {
    say(cv, "遊戲結束", 160, 76, S28, TFT_WHITE);
    snprintf(b, sizeof(b), "%lu", (unsigned long)GAMES[cfg.sel]->score);
    say(cv, b, 160, 112, S28, YEL);
    if (!newBest) { snprintf(b, sizeof(b), "最高分 %lu", (unsigned long)best[cfg.sel][cfg.level[cfg.sel]]); say(cv, b, 160, 144, S18, GRY); }
  }
  if (newBest) say(cv, "新紀錄！", 160, 144, S18, GRN);
  if (millis() - modeAt < 1000) return;       // 防止誤觸
  say(cv, "點螢幕：再玩一次    A：返回", 160, 180, S13, TFT_WHITE);
  if (tap || click) startGame();
  else if (M5.BtnA.wasPressed()) go(READY);
}

void pausedTick() {
  if (onIpad()) cv.fillScreen(0); else drawGame();
  art::veil(0, 110);
  art::panel(40, 65, 240, 115, 16, HUD_INK, 235);
  say(cv, "暫停", 160, 90, S28, TFT_WHITE);
  say(cv, pauseNote, 160, 116, S13, ORG);
  say(cv, "點螢幕：繼續", 160, 140, S13, TFT_WHITE);
  say(cv, "A：離開", 160, 158, S13, TFT_WHITE);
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

  cv.setColorDepth(16);                    // 153 KB，放在 PSRAM
  cv.setPsram(true);
  cv.createSprite(SW, SH);
  art::begin(cv.getBuffer(), sprites_bin_a);
  setupUi();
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
        pauseGame("搖桿沒有連接");
      }
    }
  }
  if (s && !stickMap.valid() && !skipStick && mode == MENU) startSetup(0);    // 新的搖桿：先學方向
  if (p != hadIpad) {
    hadIpad = p; fullPush = true;
    if (mode == PLAY) pauseGame(p ? "改用 iPad 的畫面" : "改用 Core2 的畫面");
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

  Mode shownMode = mode;                     // 這一格畫的是哪一頁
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
    bool game = shownMode == PLAY || shownMode == PAUSED || shownMode == RESULT;
    if (game) cv.pushSprite(0, 0); else ui.pushSprite(0, 0);
    fullPush = false;
  }
  delay(1);
}
