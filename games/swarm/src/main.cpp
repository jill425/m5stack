// ============================================================
//  SWARM  -  M5Stack Core2 + Unit Joystick2 的射擊遊戲
//  接線：Joystick2 接 Core2 側邊的紅色 Port A
//
//  左手：搖桿移動，按下搖桿衝刺
//  右手：在螢幕上拖曳，瞄準並射擊。沒有碰螢幕時，自動瞄準
//  A = 暫停／回到標題，B = 小聲，C = 大聲（標題畫面的 C = 設定搖桿）
//
//  遊戲規則在 game.h。可調參數在 game.h 的最上面。
// ============================================================
#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>
#include "game.h"
#include "joystick2.h"

M5Canvas cv(&M5.Display);
Preferences prefs;
Joystick2 joy;
StickMap stickMap;
swarm::Game game;
swarm::Input in;

enum Mode { TITLE, SETUP, PLAY, PAUSED, OVER };
Mode mode = TITLE;
uint32_t best = 0, modeAt = 0, lastUs = 0, vibUntil = 0;
bool newBest = false;
int volLevel = 6;

// ---- 觸控瞄準：手指碰到的位置是虛擬搖桿的中心 ----
bool  dragging = false;
float ox = 0, oy = 0;

void go(Mode m) { mode = m; modeAt = millis(); }
void buzz(uint8_t power, uint32_t ms) { M5.Power.setVibration(power); vibUntil = millis() + ms; }

void txt(const char* s, int x, int y, float size, uint16_t c) {
  cv.setTextDatum(middle_center);
  cv.setTextSize(size);
  cv.setTextColor(c);
  cv.drawString(s, x, y);
}

void changeVol(int d) {
  volLevel = constrain(volLevel + d, 0, 10);
  M5.Speaker.setVolume(volLevel * 25);
  prefs.putUInt("vol", volLevel);
  M5.Speaker.tone(880, 60, 0);
}

// ---------------------------------------------------------------
void readInput() {
  static bool wasPressed = false;
  joy.read();
  in.mx = in.my = 0;
  if (stickMap.valid() && joy.connected()) stickMap.apply(joy.rawX, joy.rawY, in.mx, in.my);
  in.click = joy.pressed && !wasPressed;
  wasPressed = joy.pressed;

  auto t = M5.Touch.getDetail();
  in.tap = false;
  in.aiming = false;
  if (t.wasPressed() && t.y < swarm::SH) {   // 不含下方三顆觸控鍵
    dragging = true;
    ox = t.x; oy = t.y;
    in.tap = true; in.tx = t.x; in.ty = t.y;
  }
  if (!t.isPressed()) dragging = false;
  if (dragging) {
    float dx = t.x - ox, dy = t.y - oy, d = sqrtf(dx * dx + dy * dy);
    if (d > 8) {
      in.aiming = true;
      in.ax = dx / d; in.ay = dy / d;
      if (d > 36) { ox = t.x - in.ax * 36; oy = t.y - in.ay * 36; }   // 中心跟著手指走
    }
  }
}

void playEvents(uint32_t e) {
  using namespace swarm;
  // 聲道 0：重要的聲音。聲道 1：射擊和打中。
  if (e & EV_DEAD)       { M5.Speaker.tone(110, 600, 0); buzz(255, 450); }
  else if (e & EV_HURT)  { M5.Speaker.tone(180, 220, 0); buzz(220, 200); }
  else if (e & EV_BOSS)  { M5.Speaker.tone(140, 500, 0); buzz(160, 300); }
  else if (e & EV_CLEAR) M5.Speaker.tone(1047, 200, 0);
  else if (e & EV_PICK)  M5.Speaker.tone(1319, 120, 0);
  else if (e & EV_HEAL)  M5.Speaker.tone(1568, 120, 0);
  else if (e & EV_DASH)  { M5.Speaker.tone(520, 70, 0); buzz(130, 50); }
  if (e & EV_KILL)       M5.Speaker.tone(330, 45, 1);
  else if (e & EV_HIT)   M5.Speaker.tone(700, 15, 1);
  else if (e & EV_SHOT)  M5.Speaker.tone(1500, 10, 1);
}

// 搖桿的燈：綠 = 生命多，黃 = 2，紅 = 1，藍 = 不在遊戲中
void updateLed() {
  if (mode != PLAY) joy.led(0x000020);
  else if (game.hp >= 3) joy.led(0x002000);
  else if (game.hp == 2) joy.led(0x201800);
  else joy.led((millis() / 200) % 2 ? 0x400000 : 0x000000);
}

// ---------------------------------------------------------------
//  設定搖桿：學會中間、右邊、上面
// ---------------------------------------------------------------
int setupStep = 0;
StickMap trial;
bool setupFailed = false;

void startSetup() { setupStep = 0; setupFailed = false; go(SETUP); }

void setupTick() {
  static const char* LINES[] = {"Release the stick.", "Hold the stick RIGHT.", "Hold the stick UP."};
  cv.fillScreen(0);
  txt("STICK SETUP", 160, 40, 3, swarm::rgb(90, 220, 255));
  txt(LINES[setupStep], 160, 100, 2, TFT_WHITE);
  txt("Then tap the screen.", 160, 130, 2, TFT_WHITE);
  if (setupFailed) txt("Not correct. Do the steps again.", 160, 165, 1, swarm::rgb(255, 80, 80));
  char b[40];
  snprintf(b, sizeof(b), "X %d   Y %d", joy.rawX, joy.rawY);
  txt(b, 160, 200, 1, TFT_LIGHTGREY);
  if (!in.tap) return;
  M5.Speaker.tone(880, 60, 0);
  if (setupStep == 0)      { trial.cx = joy.rawX; trial.cy = joy.rawY; setupStep = 1; }
  else if (setupStep == 1) { trial.rx = joy.rawX - trial.cx; trial.ry = joy.rawY - trial.cy; setupStep = 2; }
  else {
    trial.ux = joy.rawX - trial.cx; trial.uy = joy.rawY - trial.cy;
    trial.magic = StickMap::MAGIC;
    if (trial.valid()) {
      stickMap = trial;
      prefs.putBytes("stick", &stickMap, sizeof(stickMap));
      go(TITLE);
    } else {
      setupStep = 0;
      setupFailed = true;
    }
  }
}

// ---------------------------------------------------------------
void titleTick() {
  uint16_t blue = swarm::rgb(90, 220, 255), pink = swarm::rgb(255, 80, 160);
  cv.fillScreen(0);
  float a = millis() / 1500.0f;
  for (int i = 0; i < 14; i++) {
    float t = a + i * 0.449f;
    cv.fillCircle(160 + cosf(t) * 145, 62 + sinf(t) * 42, 3, i % 2 ? pink : blue);
  }
  txt("SWARM", 160, 62, 6, TFT_WHITE);
  txt("Stick: move.  Press the stick: dash.", 160, 128, 1, TFT_WHITE);
  txt("Drag on the screen: aim and shoot.", 160, 143, 1, TFT_WHITE);
  txt("No touch: automatic aim.", 160, 158, 1, TFT_WHITE);
  if ((millis() / 500) % 2) txt("PRESS THE STICK", 160, 185, 2, swarm::rgb(255, 210, 60));
  char b[24];
  snprintf(b, sizeof(b), "BEST %lu", (unsigned long)best);
  txt(b, 160, 210, 1, blue);
  txt("C: stick setup", 266, 230, 1, TFT_LIGHTGREY);
  cv.drawCircle(24, 214, 16, TFT_DARKGREY);   // 顯示搖桿現在的方向
  cv.fillCircle(24 + in.mx * 12, 214 + in.my * 12, 4, blue);
  if (M5.BtnC.wasPressed()) { startSetup(); return; }
  if (millis() - modeAt > 400 && (in.click || in.tap)) {
    srand(micros());
    game.begin();
    go(PLAY);
  }
}

void playTick(float dt) {
  if (M5.BtnA.wasPressed()) { go(PAUSED); return; }
  game.events = 0;
  game.update(in, dt);
  game.draw(cv);
  playEvents(game.events);
  if (in.aiming) {   // 顯示虛擬搖桿
    cv.drawCircle(ox, oy, 18, TFT_DARKGREY);
    cv.fillCircle(ox + in.ax * 18, oy + in.ay * 18, 4, TFT_LIGHTGREY);
  }
  if (game.phase == swarm::Game::DEAD) {
    newBest = game.score > best;
    if (newBest) { best = game.score; prefs.putUInt("best", best); }
    go(OVER);
  }
}

void overTick(float dt) {
  game.update(in, dt);   // 火花繼續動
  game.draw(cv);
  char b[32];
  cv.fillRoundRect(40, 60, 240, 130, 10, 0);
  cv.drawRoundRect(40, 60, 240, 130, 10, TFT_WHITE);
  txt("GAME OVER", 160, 84, 3, swarm::rgb(255, 80, 80));
  snprintf(b, sizeof(b), "SCORE %lu", (unsigned long)game.score);
  txt(b, 160, 115, 2, TFT_WHITE);
  if (newBest) txt("NEW BEST!", 160, 140, 2, swarm::rgb(255, 210, 60));
  else { snprintf(b, sizeof(b), "BEST %lu", (unsigned long)best); txt(b, 160, 140, 2, TFT_LIGHTGREY); }
  if (millis() - modeAt < 1000) return;   // 防止誤觸
  txt("Press the stick to play again.", 160, 168, 1, TFT_WHITE);
  if (in.click) { game.begin(); go(PLAY); }
  else if (M5.BtnA.wasPressed()) go(TITLE);
}

void pausedTick() {
  game.draw(cv);
  cv.fillRoundRect(50, 75, 220, 95, 10, 0);
  cv.drawRoundRect(50, 75, 220, 95, 10, TFT_WHITE);
  txt("PAUSED", 160, 98, 3, TFT_WHITE);
  txt("Press the stick to continue.", 160, 130, 1, TFT_WHITE);
  txt("A: go to the title.", 160, 148, 1, TFT_WHITE);
  if (in.click) go(PLAY);
  else if (M5.BtnA.wasPressed()) go(TITLE);
}

void noStickTick() {
  if (mode == PLAY) go(PAUSED);   // 線掉了：先暫停
  cv.fillScreen(0);
  txt("NO JOYSTICK", 160, 80, 3, swarm::rgb(255, 80, 80));
  txt("Connect Unit Joystick2", 160, 125, 2, TFT_WHITE);
  txt("to the red Port A.", 160, 148, 2, TFT_WHITE);
}

// ---------------------------------------------------------------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(1);
  prefs.begin("swarm", false);
  best = prefs.getUInt("best", 0);
  volLevel = constrain((int)prefs.getUInt("vol", 6), 0, 10);
  M5.Speaker.setVolume(volLevel * 25);

  cv.setColorDepth(8);          // 77KB，放得進內部記憶體，畫圖比 PSRAM 快
  cv.setPsram(false);
  if (!cv.createSprite(swarm::SW, swarm::SH)) {
    cv.setPsram(true);
    cv.createSprite(swarm::SW, swarm::SH);
  }

  joy.begin();
  stickMap = StickMap();
  if (prefs.getBytesLength("stick") == sizeof(stickMap)) prefs.getBytes("stick", &stickMap, sizeof(stickMap));
  if (!stickMap.valid()) startSetup();
  lastUs = micros();
}

void loop() {
  M5.update();
  uint32_t now = micros();
  float dt = (now - lastUs) / 1e6f;
  lastUs = now;
  if (dt > 0.05f) dt = 0.05f;   // 畫面變慢時，遊戲變慢，不會跳過碰撞

  readInput();
  if (vibUntil && (int32_t)(millis() - vibUntil) >= 0) { M5.Power.setVibration(0); vibUntil = 0; }
  if (mode != TITLE || !joy.connected()) {
    if (M5.BtnB.wasPressed()) changeVol(-1);
    if (M5.BtnC.wasPressed()) changeVol(+1);
  }

  if (!joy.connected()) noStickTick();
  else switch (mode) {
    case TITLE:  titleTick(); break;
    case SETUP:  setupTick(); break;
    case PLAY:   playTick(dt); break;
    case PAUSED: pausedTick(); break;
    case OVER:   overTick(dt); break;
  }
  updateLed();
  cv.pushSprite(0, 0);
  delay(1);
}
