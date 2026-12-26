// ============================================================
//  CORE2 ARCADE  -  M5Stack Core2 v1.3 遊戲機
//  需要程式庫：M5Unified（會一併安裝 M5GFX）
//  開發板：M5Stack -> M5Core2
//
//  開機畫面 -> 首頁：GAMES（6 款小遊戲）／iPAD（5 款 iPad 體感遊戲，Core2 當手把）
//  按螢幕下方左邊的觸控鍵（A）= 返回上一層
//
//  遊戲：Racer（傾斜賽車）、Mole（打地鼠）、Bricks（打磚塊）、
//        Snake（貪食蛇）、Simon（記憶節奏）、Flappy（點擊飛行）
//  最高分會存在機器裡，關機後還在
//
//  iPAD：Core2 開 Wi-Fi 熱點「Core2-Space」，iPad 連上後用 Safari 開 http://192.168.4.1
//        選單裡有雪橇送禮、搖鈴節奏、雪球大戰、裝飾聖誕樹、Star Drift（程式在 space.ino）
//  音量：觸控鍵 B = 小聲、C = 大聲（SPACE 模式以外，會記住）
// ============================================================
#include <M5Unified.h>
#include <Preferences.h>

#include <esp_partition.h>
#include <WiFi.h>            // SPACE：Core2 開熱點給 iPad 連（放這裡，space.ino 的函式宣告才找得到型別）
#include <WebServer.h>

// ===== 可調參數 =====
static const int   TILT_AXIS = 0;      // Racer：0 = IMU 的 X 軸, 1 = Y 軸（傾斜沒反應時改這個）
static const float TILT_SIGN = 1.0f;   // Racer：左右反了就改成 -1.0f
static const float GAIN      = 30.0f;  // Racer 靈敏度（建議 20~45）
static const float CURVE     = 0.7f;   // Racer：越小，小角度越靈敏（0.5~1.0）
static const float SMOOTH    = 0.65f;  // Racer：越大反應越直接，越小越平滑
static const float DEADZONE  = 0.02f;  // Racer、Bricks：傾斜死區（單位 g）
static const float BRICK_GAIN = 40.0f; // Bricks 傾斜控制擋板的靈敏度（建議 25~60）
static const int   VOLUME    = 140;    // 第一次開機的預設音量 0~255（之後用觸控鍵 B/C 調整）
// ====================

M5Canvas cv(&M5.Display);
Preferences prefs;
int W, H;

static inline uint32_t c565(uint8_t r, uint8_t g, uint8_t b) { return cv.color565(r, g, b); }

// ---------------------------------------------------------------
//  輸入：觸控 + 左下角 A 鍵
// ---------------------------------------------------------------
bool tapLatch = false, backLatch = false, btnBLatch = false, btnCLatch = false, touching = false;
int tapX = 0, tapY = 0, touchX = 0, touchY = 0;

void pollInput() {
  auto t = M5.Touch.getDetail();
  touching = false;
  if (t.y < H) {   // 只算螢幕範圍，不含下方三顆觸控鍵
    if (t.wasPressed()) { tapLatch = true; tapX = t.x; tapY = t.y; }
    if (t.isPressed())  { touching = true; touchX = t.x; touchY = t.y; }
  }
  if (M5.BtnA.wasPressed()) backLatch = true;
  if (M5.BtnB.wasPressed()) btnBLatch = true;
  if (M5.BtnC.wasPressed()) btnCLatch = true;
}
bool takeTap()  { bool r = tapLatch;  tapLatch = false;  return r; }
bool takeBack() { bool r = backLatch; backLatch = false; return r; }
bool takeBtnB() { bool r = btnBLatch; btnBLatch = false; return r; }
bool takeBtnC() { bool r = btnCLatch; btnCLatch = false; return r; }

// ---------------------------------------------------------------
//  聲音、震動、文字
// ---------------------------------------------------------------
uint32_t vibUntil = 0;
void beep(float f, uint32_t ms) { M5.Speaker.tone(f, ms); }
void buzz(uint32_t ms) { M5.Power.setVibration(200); vibUntil = millis() + ms; }

// ---- 音量：觸控鍵 B = 小聲、C = 大聲（0~10 階，會記住）----
int volLevel = 6;
uint32_t volToastUntil = 0;

void changeVol(int d) {
  volLevel = constrain(volLevel + d, 0, 10);
  M5.Speaker.setVolume(volLevel * 25);
  prefs.putUInt("vol", volLevel);
  volToastUntil = millis() + 1200;
  if (volLevel > 0) beep(880, 80);   // 讓你聽到目前的音量
}

// 畫在最上層（直接畫到螢幕上），音量調整後顯示約 1 秒
void drawVolToast() {
  if (!volToastUntil) return;
  int x = W / 2 - 62, y = 4;
  M5.Display.fillRoundRect(x, y, 124, 24, 8, TFT_BLACK);
  M5.Display.drawRoundRect(x, y, 124, 24, 8, TFT_WHITE);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.setTextSize(1);
  M5.Display.drawString(volLevel == 0 ? "MUTE" : "VOL", x + 22, y + 12);
  for (int i = 0; i < 10; i++)
    M5.Display.fillRect(x + 42 + i * 7, y + 8, 5, 8, i < volLevel ? TFT_GREEN : TFT_DARKGREY);
}

// align: 0 置中, 1 靠左上, 2 靠右上
void txt(const char* s, int x, int y, float size, uint32_t color, int align = 0) {
  cv.setTextSize(size);
  cv.setTextColor(color);
  cv.setTextDatum(align == 0 ? middle_center : (align == 1 ? top_left : top_right));
  cv.drawString(s, x, y);
}

// ---------------------------------------------------------------
//  遊戲框架
// ---------------------------------------------------------------
enum Mode { SPLASH, HOME, MENU, SPACE, READY, PLAY, OVER };   // MENU = 遊戲選單, SPACE = iPad 太空遊戲
Mode mode = SPLASH;
int cur = -1;
uint32_t score = 0;
const int NG = 6;
uint32_t best[NG];
bool newBest = false;
uint32_t overAt = 0;

struct Game {
  const char* name;
  const char* l1;
  const char* l2;
  void (*begin)();
  void (*tick)();
  void (*readyExtra)();
};
extern Game games[NG];

uint32_t gameColor(int i) {
  switch (i) {
    case 0: return c565(240, 200, 0);
    case 1: return c565(200, 130, 60);
    case 2: return c565(240, 90, 60);
    case 3: return c565(60, 200, 90);
    case 4: return c565(80, 140, 255);
    default: return c565(255, 160, 40);
  }
}

void goMenu() {
  mode = MENU;
  cur = -1;
  tapLatch = false;
  backLatch = false;
  M5.Speaker.stop();
}

void goHome() {
  mode = HOME;
  cur = -1;
  tapLatch = false;
  backLatch = false;
  M5.Speaker.stop();
}

void startPlay() {
  score = 0;
  newBest = false;
  tapLatch = false;
  games[cur].begin();
  mode = PLAY;
}

void gameOver() {
  if (score > best[cur]) {
    best[cur] = score;
    newBest = true;
    char k[8];
    snprintf(k, sizeof(k), "s%d", cur);
    prefs.putUInt(k, score);
  } else {
    newBest = false;
  }
  buzz(350);
  beep(160, 350);
  mode = OVER;
  overAt = millis();
  tapLatch = false;
}

void hud() {
  char b[24];
  snprintf(b, sizeof(b), "SCORE %lu", (unsigned long)score);
  txt(b, 4, 4, 2, TFT_WHITE, 1);
  txt("A = MENU", W - 4, 4, 1, TFT_LIGHTGREY, 2);
}

// ---------------------------------------------------------------
//  1. Racer 傾斜賽車
// ---------------------------------------------------------------
const int CAR_W = 24, CAR_H = 40, ROAD_M = 20;
struct Obs { float x, y; bool on; };
Obs obs[5];
float neutralTilt = 0, carX = 0, carVel = 0, rSpeed = 4, lineOff = 0;
uint32_t lastSpawn = 0;

float readTilt() {
  float ax, ay, az;
  M5.Imu.getAccel(&ax, &ay, &az);
  return (TILT_AXIS == 0 ? ax : ay) * TILT_SIGN;
}

void drawCar(int x, int y, uint32_t color) {
  cv.fillRoundRect(x, y, CAR_W, CAR_H, 5, color);
  cv.fillRect(x + 4, y + 8, CAR_W - 8, 10, TFT_CYAN);
  cv.fillRect(x - 2, y + 4, 3, 10, TFT_BLACK);
  cv.fillRect(x + CAR_W - 1, y + 4, 3, 10, TFT_BLACK);
  cv.fillRect(x - 2, y + CAR_H - 14, 3, 10, TFT_BLACK);
  cv.fillRect(x + CAR_W - 1, y + CAR_H - 14, 3, 10, TFT_BLACK);
}

void racerReadyExtra() {   // 傾斜指示條：確認方向對不對
  float t = readTilt();
  cv.drawRect(20, 176, W - 40, 16, TFT_WHITE);
  int cx = W / 2 + (int)(constrain(t, -0.6f, 0.6f) / 0.6f * (W / 2 - 22));
  cv.fillRect(cx - 4, 178, 8, 12, TFT_YELLOW);
  txt("Tilt right. The bar moves right.", W / 2, 202, 1, TFT_LIGHTGREY);
  txt("If not, change TILT_SIGN.", W / 2, 214, 1, TFT_LIGHTGREY);
}

void racerBegin() {
  neutralTilt = readTilt();   // 開始當下的角度 = 直行
  carX = W / 2 - CAR_W / 2;
  carVel = 0;
  rSpeed = 4.0f;
  lineOff = 0;
  lastSpawn = millis();
  for (auto& o : obs) o.on = false;
}

void racerTick() {
  float t = readTilt() - neutralTilt;
  float target = 0;
  if (fabsf(t) > DEADZONE) {
    float mag = powf(fabsf(t), CURVE) * GAIN;
    target = (t > 0) ? mag : -mag;
  }
  carVel = carVel * (1.0f - SMOOTH) + target * SMOOTH;
  carX += carVel;
  carX = constrain(carX, ROAD_M + 2, W - ROAD_M - CAR_W - 2);

  rSpeed += 0.003f;
  lineOff += rSpeed;
  if (lineOff >= 40) lineOff -= 40;

  int interval = max(450, 1100 - (int)(rSpeed * 60));
  if ((int)(millis() - lastSpawn) > interval) {
    for (auto& o : obs) {
      if (!o.on) {
        o.x = ROAD_M + 4 + random(0, W - 2 * ROAD_M - CAR_W - 8);
        o.y = -CAR_H;
        o.on = true;
        break;
      }
    }
    lastSpawn = millis();
  }

  int carY = H - CAR_H - 16;
  cv.fillScreen(TFT_DARKGREEN);
  cv.fillRect(ROAD_M, 0, W - 2 * ROAD_M, H, 0x4208);
  for (int y = -40 + (int)lineOff; y < H; y += 40) cv.fillRect(W / 2 - 2, y, 4, 20, TFT_WHITE);

  for (auto& o : obs) {
    if (!o.on) continue;
    o.y += rSpeed;
    if (o.y > H) { o.on = false; score += 10; continue; }
    drawCar((int)o.x, (int)o.y, TFT_RED);
    bool hit = carX < o.x + CAR_W && carX + CAR_W > o.x && carY < o.y + CAR_H && carY + CAR_H > o.y;
    if (hit) {
      drawCar((int)carX, carY, TFT_YELLOW);
      hud();
      cv.pushSprite(0, 0);
      gameOver();
      return;
    }
  }
  drawCar((int)carX, carY, TFT_YELLOW);
  score++;
  hud();
  cv.pushSprite(0, 0);
}

// ---------------------------------------------------------------
//  2. Mole 打地鼠（30 秒）
// ---------------------------------------------------------------
uint8_t moleSt[9];          // 0 空, 1 冒頭, 2 被打中
uint32_t moleEnd[9];
uint32_t moleGameEnd = 0, moleNext = 0;
int holeX(int i) { return W / 6 + (i % 3) * (W / 3); }
int holeY(int i) { return 62 + (i / 3) * 66; }

void moleBegin() {
  memset(moleSt, 0, sizeof(moleSt));
  moleGameEnd = millis() + 30000;
  moleNext = millis() + 500;
}

void moleTick() {
  uint32_t now = millis();
  int32_t left = (int32_t)(moleGameEnd - now);
  int elapsed = 30000 - (left > 0 ? left : 0);

  if ((int32_t)(now - moleNext) >= 0 && left > 0) {
    for (int tries = 0; tries < 8; tries++) {
      int h = random(9);
      if (moleSt[h] == 0) {
        moleSt[h] = 1;
        moleEnd[h] = now + max(450, 950 - elapsed / 60);
        break;
      }
    }
    moleNext = now + max(260, 700 - elapsed / 50);
  }

  if (takeTap() && left > 0) {
    bool hitAny = false;
    for (int i = 0; i < 9; i++) {
      if (abs(tapX - holeX(i)) < 42 && abs(tapY - (holeY(i) - 6)) < 32) {
        if (moleSt[i] == 1) {
          moleSt[i] = 2;
          moleEnd[i] = now + 200;
          score++;
          hitAny = true;
          beep(880, 60);
        }
        break;
      }
    }
    if (!hitAny) beep(200, 50);
  }

  for (int i = 0; i < 9; i++) {
    if (moleSt[i] != 0 && (int32_t)(now - moleEnd[i]) >= 0) moleSt[i] = 0;
  }

  cv.fillScreen(c565(40, 130, 50));
  for (int i = 0; i < 9; i++) {
    int cx = holeX(i), cy = holeY(i);
    cv.fillEllipse(cx, cy + 12, 32, 11, c565(45, 28, 12));
    if (moleSt[i] != 0) {
      bool hit = (moleSt[i] == 2);
      cv.fillCircle(cx, cy - 4, 20, hit ? c565(230, 90, 60) : c565(150, 90, 40));
      if (hit) {   // 被打中：叉叉眼
        cv.drawLine(cx - 9, cy - 11, cx - 3, cy - 5, TFT_BLACK);
        cv.drawLine(cx - 9, cy - 5, cx - 3, cy - 11, TFT_BLACK);
        cv.drawLine(cx + 3, cy - 11, cx + 9, cy - 5, TFT_BLACK);
        cv.drawLine(cx + 3, cy - 5, cx + 9, cy - 11, TFT_BLACK);
      } else {
        cv.fillCircle(cx - 7, cy - 9, 3, TFT_BLACK);
        cv.fillCircle(cx + 7, cy - 9, 3, TFT_BLACK);
      }
      cv.fillCircle(cx, cy - 1, 5, c565(255, 150, 150));
    }
  }

  hud();
  char b[16];
  snprintf(b, sizeof(b), "%ds", (int)((left > 0 ? left : 0) + 999) / 1000);
  txt(b, W / 2, 12, 2, TFT_YELLOW);   // 剩餘秒數，置中
  cv.pushSprite(0, 0);

  if (left <= 0) gameOver();
}

// ---------------------------------------------------------------
//  3. Bricks 打磚塊（手指在螢幕上左右拖動擋板，點一下發球）
// ---------------------------------------------------------------
const int BCOLS = 10, BROWS = 5, BRK_W = 30, BRK_H = 12, BRK_Y0 = 30;
const int PADW = 56, PADH = 8;
int PADY;
uint8_t bricks[BROWS][BCOLS];
int bricksLeft, lives;
float bx, by, bvx, bvy, bspeed, padX;
bool launched;

void buildBricks() {
  for (int r = 0; r < BROWS; r++)
    for (int c = 0; c < BCOLS; c++) bricks[r][c] = 1;
  bricksLeft = BROWS * BCOLS;
}

void resetBall() {
  launched = false;
  tapLatch = false;
}

float padVel = 0, brickNeutral = 0;

void breakBegin() {
  PADY = H - 24;
  lives = 3;
  bspeed = 4.0f;
  padX = W / 2;
  padVel = 0;
  brickNeutral = readTilt();   // 開始當下的角度 = 擋板不動
  buildBricks();
  resetBall();
}

void breakTick() {
  static bool wasTouching = false;
  static float grabOff = 0;
  if (touching) {   // 手指在螢幕上：擋板跟著手指移動（相對拖動，點一下發球不會讓擋板跳掉）
    if (!wasTouching) grabOff = padX - touchX;
    padX = touchX + grabOff;
    padVel = 0;
    wasTouching = true;
  } else {          // 手指離開：用傾斜控制擋板
    wasTouching = false;
    float t = readTilt() - brickNeutral;
    float target = 0;
    if (fabsf(t) > DEADZONE) {
      float mag = powf(fabsf(t), CURVE) * BRICK_GAIN;
      target = (t > 0) ? mag : -mag;
    }
    padVel = padVel * (1.0f - SMOOTH) + target * SMOOTH;
    padX += padVel;
  }
  padX = constrain(padX, PADW / 2, W - PADW / 2);

  if (!launched) {
    bx = padX;
    by = PADY - 6;
    if (takeTap()) {
      launched = true;
      bvx = (random(2) ? 1 : -1) * bspeed * 0.5f;
      bvy = -bspeed * 0.87f;
    }
  } else {
    float nx = bx + bvx, ny = by + bvy;
    if (nx < 4)     { nx = 4;     bvx = -bvx; beep(300, 30); }
    if (nx > W - 4) { nx = W - 4; bvx = -bvx; beep(300, 30); }
    if (ny < 26)    { ny = 26;    bvy = -bvy; beep(300, 30); }

    // 擋板
    if (bvy > 0 && ny + 4 >= PADY && by + 4 <= PADY + PADH && fabsf(nx - padX) <= PADW / 2 + 4) {
      float hit = constrain((nx - padX) / (PADW / 2), -1.0f, 1.0f);
      float ang = hit * 1.05f;
      bvx = bspeed * sinf(ang);
      bvy = -bspeed * cosf(ang);
      ny = PADY - 4;
      beep(500, 30);
    }

    // 磚塊
    if (ny >= BRK_Y0) {
      int c = (int)(nx / (BRK_W + 2));
      int r = (int)((ny - BRK_Y0) / (BRK_H + 2));
      if (c >= 0 && c < BCOLS && r >= 0 && r < BROWS && bricks[r][c]) {
        bricks[r][c] = 0;
        bricksLeft--;
        score += 10;
        int pc = (int)(bx / (BRK_W + 2));
        if (pc != c) bvx = -bvx; else bvy = -bvy;
        nx = bx;
        ny = by;
        beep(600 + r * 120, 40);
      }
    }

    bx = nx;
    by = ny;

    if (by > H + 6) {   // 球掉了
      lives--;
      buzz(150);
      beep(200, 150);
      if (lives <= 0) {
        cv.pushSprite(0, 0);
        gameOver();
        return;
      }
      resetBall();
    }
    if (bricksLeft == 0) {   // 清光：加速、重排
      bspeed = min(7.0f, bspeed + 0.6f);
      buildBricks();
      resetBall();
    }
  }

  cv.fillScreen(TFT_BLACK);
  uint32_t rowCol[BROWS] = { TFT_RED, TFT_ORANGE, TFT_YELLOW, TFT_GREEN, TFT_CYAN };
  for (int r = 0; r < BROWS; r++)
    for (int c = 0; c < BCOLS; c++)
      if (bricks[r][c]) cv.fillRect(c * (BRK_W + 2) + 1, BRK_Y0 + r * (BRK_H + 2), BRK_W, BRK_H, rowCol[r]);
  cv.fillRoundRect((int)(padX - PADW / 2), PADY, PADW, PADH, 3, TFT_WHITE);
  cv.fillCircle((int)bx, (int)by, 4, TFT_WHITE);

  hud();
  char b[16];
  snprintf(b, sizeof(b), "LIVES %d", lives);
  txt(b, W / 2, 6, 1, TFT_LIGHTGREY);
  if (!launched) txt("TOUCH TO START THE BALL", W / 2, H / 2 + 20, 2, TFT_YELLOW);
  cv.pushSprite(0, 0);
}

// ---------------------------------------------------------------
//  4. Snake 貪食蛇（點左半邊左轉，點右半邊右轉；邊緣會穿越）
// ---------------------------------------------------------------
const int SC = 15, SCOLS = 21, SROWS = 14, SOX = 2, SOY = 28;
int sx[SCOLS * SROWS + 2], sy[SCOLS * SROWS + 2];
int slen, sdir, moveDir, fx, fy;
uint32_t nextStep;
const int DX[4] = { 0, 1, 0, -1 };
const int DY[4] = { -1, 0, 1, 0 };

bool onSnake(int x, int y) {
  for (int i = 0; i < slen; i++)
    if (sx[i] == x && sy[i] == y) return true;
  return false;
}
void placeFood() {
  do {
    fx = random(SCOLS);
    fy = random(SROWS);
  } while (onSnake(fx, fy));
}

void snakeBegin() {
  slen = 3;
  for (int i = 0; i < slen; i++) { sx[i] = 10 - i; sy[i] = 7; }
  sdir = moveDir = 1;
  placeFood();
  nextStep = millis() + 500;
}

void snakeTick() {
  if (takeTap()) {
    int nd = (tapX < W / 2) ? (sdir + 3) % 4 : (sdir + 1) % 4;
    if (nd != (moveDir + 2) % 4) sdir = nd;
  }

  bool dead = false;
  if ((int32_t)(millis() - nextStep) >= 0) {
    moveDir = sdir;
    int nx = (sx[0] + DX[moveDir] + SCOLS) % SCOLS;
    int ny = (sy[0] + DY[moveDir] + SROWS) % SROWS;
    bool ate = (nx == fx && ny == fy);
    int limit = ate ? slen : slen - 1;   // 沒吃到時，尾巴會讓開
    for (int i = 0; i < limit; i++)
      if (sx[i] == nx && sy[i] == ny) dead = true;
    if (!dead) {
      if (ate) slen++;
      memmove(&sx[1], &sx[0], (slen - 1) * sizeof(int));
      memmove(&sy[1], &sy[0], (slen - 1) * sizeof(int));
      sx[0] = nx;
      sy[0] = ny;
      if (ate) {
        score += 10;
        beep(900, 50);
        placeFood();
      }
      nextStep = millis() + max(75, 150 - slen * 2);
    }
  }

  cv.fillScreen(TFT_BLACK);
  cv.drawRect(SOX - 1, SOY - 1, SCOLS * SC + 2, SROWS * SC + 2, TFT_DARKGREY);
  cv.fillCircle(SOX + fx * SC + SC / 2, SOY + fy * SC + SC / 2, SC / 2 - 1, TFT_RED);
  for (int i = slen - 1; i >= 0; i--)
    cv.fillRoundRect(SOX + sx[i] * SC + 1, SOY + sy[i] * SC + 1, SC - 2, SC - 2, 3,
                     i == 0 ? TFT_YELLOW : TFT_GREEN);
  hud();
  cv.pushSprite(0, 0);
  if (dead) gameOver();
}

// ---------------------------------------------------------------
//  5. Simon 記憶節奏（看順序，照著點）
// ---------------------------------------------------------------
enum SimonState { S_WAIT, S_LIT, S_INPUT };
SimonState simonSt;
uint8_t seq[60];
int seqLen, showIdx, inIdx, lit;
uint32_t phaseT, litUntil;
const float SIMON_TONE[4] = { 330, 392, 262, 523 };

void addStep() {
  if (seqLen < 60) seq[seqLen++] = random(4);
  showIdx = 0;
}

void simonBegin() {
  seqLen = 0;
  lit = -1;
  addStep();
  simonSt = S_WAIT;
  phaseT = millis() + 900;
}

void simonTick() {
  uint32_t now = millis();

  if (lit >= 0 && (int32_t)(now - litUntil) >= 0) {
    lit = -1;
    if (simonSt == S_LIT) {
      simonSt = S_WAIT;
      phaseT = now + 150;
      showIdx++;
    }
  }

  if (simonSt == S_WAIT && (int32_t)(now - phaseT) >= 0) {
    if (showIdx < seqLen) {
      lit = seq[showIdx];
      litUntil = now + max(180, 420 - seqLen * 12);
      beep(SIMON_TONE[lit], litUntil - now);
      simonSt = S_LIT;
    } else {
      simonSt = S_INPUT;
      inIdx = 0;
      tapLatch = false;
    }
  }

  bool wrong = false;
  if (simonSt == S_INPUT) {
    if (takeTap() && tapY >= 24) {
      int q = (tapX >= W / 2 ? 1 : 0) + (tapY >= 24 + (H - 24) / 2 ? 2 : 0);
      lit = q;
      litUntil = now + 220;
      beep(SIMON_TONE[q], 200);
      if (q != seq[inIdx]) {
        wrong = true;
      } else {
        inIdx++;
        if (inIdx == seqLen) {
          score = seqLen;
          addStep();
          simonSt = S_WAIT;
          phaseT = now + 900;
        }
      }
    }
  } else {
    tapLatch = false;   // 播放中的點擊不算
  }

  cv.fillScreen(TFT_BLACK);
  uint32_t dim[4]    = { c565(110, 20, 20), c565(20, 100, 30), c565(120, 100, 10), c565(20, 40, 130) };
  uint32_t bright[4] = { c565(255, 70, 70), c565(80, 255, 100), c565(255, 230, 40), c565(90, 140, 255) };
  int qh = (H - 24) / 2;
  for (int q = 0; q < 4; q++) {
    int x = (q % 2) * (W / 2), y = 24 + (q / 2) * qh;
    cv.fillRoundRect(x + 3, y + 3, W / 2 - 6, qh - 6, 10, (lit == q) ? bright[q] : dim[q]);
  }
  hud();
  txt(simonSt == S_INPUT ? "YOUR TURN" : "WATCH", W / 2, 8, 1, TFT_YELLOW);
  cv.pushSprite(0, 0);

  if (wrong) gameOver();
}

// ---------------------------------------------------------------
//  6. Flappy 點擊飛行（點螢幕拍翅膀，穿過水管）
// ---------------------------------------------------------------
struct Pipe { float x; int gapY; bool scored; };
Pipe pipes[3];
float fyPos, fvy;
const int PIPE_W = 36, PIPE_GAP = 80, BIRD_X = 80, BIRD_R = 9, PIPE_SPACING = 160;

int randGapY() { return random(40, H - 40 - PIPE_GAP); }

void flappyBegin() {
  fyPos = H / 2;
  fvy = 0;
  for (int i = 0; i < 3; i++) {
    pipes[i].x = 260 + i * PIPE_SPACING;
    pipes[i].gapY = randGapY();
    pipes[i].scored = false;
  }
}

void flappyTick() {
  if (takeTap()) { fvy = -5.0f; beep(700, 40); }
  fvy += 0.38f;
  fyPos += fvy;

  float spd = min(4.5f, 2.8f + score * 0.04f);
  bool dead = false;
  for (auto& p : pipes) {
    p.x -= spd;
    if (p.x < -PIPE_W) {
      p.x += 3 * PIPE_SPACING;
      p.gapY = randGapY();
      p.scored = false;
    }
    if (!p.scored && p.x + PIPE_W < BIRD_X - BIRD_R) {
      p.scored = true;
      score++;
      beep(1000, 50);
    }
    if (BIRD_X + BIRD_R > p.x && BIRD_X - BIRD_R < p.x + PIPE_W &&
        (fyPos - BIRD_R < p.gapY || fyPos + BIRD_R > p.gapY + PIPE_GAP))
      dead = true;
  }
  if (fyPos - BIRD_R < 22 || fyPos + BIRD_R > H) dead = true;

  cv.fillScreen(c565(80, 190, 230));
  for (auto& p : pipes) {
    int x = (int)p.x;
    cv.fillRect(x, 0, PIPE_W, p.gapY, TFT_GREEN);
    cv.fillRect(x - 3, p.gapY - 12, PIPE_W + 6, 12, TFT_DARKGREEN);
    cv.fillRect(x, p.gapY + PIPE_GAP, PIPE_W, H, TFT_GREEN);
    cv.fillRect(x - 3, p.gapY + PIPE_GAP, PIPE_W + 6, 12, TFT_DARKGREEN);
  }
  cv.fillCircle(BIRD_X, (int)fyPos, BIRD_R, TFT_YELLOW);
  cv.fillCircle(BIRD_X + 4, (int)fyPos - 3, 3, TFT_WHITE);
  cv.fillCircle(BIRD_X + 5, (int)fyPos - 3, 1, TFT_BLACK);
  cv.fillRect(BIRD_X + 6, (int)fyPos + 1, 7, 4, TFT_ORANGE);
  hud();
  cv.pushSprite(0, 0);
  if (dead) gameOver();
}

// ---------------------------------------------------------------
//  遊戲表（選單順序）
// ---------------------------------------------------------------
Game games[NG] = {
  { "Racer",  "Tilt Core2 to turn.",  "Do not hit the red cars.",  racerBegin,  racerTick,  racerReadyExtra },
  { "Mole",   "Touch the moles.",     "You have 30 seconds.", moleBegin,   moleTick,   nullptr },
  { "Bricks", "Tilt Core2 to move.",  "Touch to start the ball.", breakBegin,  breakTick,  nullptr },
  { "Snake",  "Touch LEFT or RIGHT",  "to turn the snake.",  snakeBegin,  snakeTick,  nullptr },
  { "Simon",  "Look at the sequence.", "Then touch the same keys.", simonBegin,  simonTick,  nullptr },
  { "Flappy", "Touch to go up.",      "Do not hit the pipes.", flappyBegin, flappyTick, nullptr },
};

// ---------------------------------------------------------------
//  開機畫面
// ---------------------------------------------------------------
uint32_t splashT0;

void tickSplash() {
  uint32_t t = millis() - splashT0;

  static int note = 0;   // 開機音效
  static const uint16_t nf[4] = { 523, 659, 784, 1047 };
  static const uint16_t nt[4] = { 0, 140, 280, 420 };
  if (note < 4 && t >= nt[note]) { beep(nf[note], 120); note++; }

  float p = t / 700.0f;
  if (p > 1.0f) p = 1.0f;
  float e = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);   // 由快到慢

  cv.fillScreen(TFT_BLACK);

  uint32_t bars[6] = { TFT_RED, TFT_ORANGE, TFT_YELLOW, TFT_GREEN, TFT_CYAN, TFT_BLUE };
  for (int i = 0; i < 6; i++) {
    int x = (int)(-W + (W * e)) - i * 8;
    cv.fillRect(x, 30 + i * 5, W, 4, bars[i]);
  }

  int tx = (int)(-120 + (W / 2 + 120) * e);
  int ax = (int)(W + 120 - (W / 2 + 120) * e);
  txt("CORE2", tx, 96, 5, TFT_YELLOW);
  txt("ARCADE", ax, 144, 4, TFT_WHITE);

  // 路面和跑過去的小車
  cv.fillRect(0, 196, W, 2, TFT_DARKGREY);
  for (int x = -(int)((t / 4) % 40); x < W; x += 40) cv.fillRect(x, 207, 20, 2, TFT_DARKGREY);
  int carx = (int)((t / 5) % (W + 80)) - 40;
  cv.fillRoundRect(carx, 176, 30, 12, 3, TFT_RED);
  cv.fillRect(carx + 8, 170, 14, 8, TFT_RED);
  cv.fillRect(carx + 10, 172, 10, 5, TFT_CYAN);
  cv.fillCircle(carx + 7, 189, 4, TFT_WHITE);
  cv.fillCircle(carx + 23, 189, 4, TFT_WHITE);

  if (t > 1200 && ((t / 450) % 2) == 0) txt("TOUCH THE SCREEN TO START", W / 2, 226, 2, TFT_LIGHTGREY);
  cv.pushSprite(0, 0);

  if (takeTap() || t > 8000) {
    beep(1200, 60);
    goHome();
  }
}

// ---------------------------------------------------------------
//  選單
// ---------------------------------------------------------------
const int TILE_W = 100, TILE_H = 86, TILE_GX = 7, TILE_GY = 6, TILE_X0 = 3, TILE_Y0 = 40;

void tileRect(int i, int& x, int& y) {
  x = TILE_X0 + (i % 3) * (TILE_W + TILE_GX);
  y = TILE_Y0 + (i / 3) * (TILE_H + TILE_GY);
}

void drawIcon(int i, int cx, int cy) {
  switch (i) {
    case 0:   // 車
      cv.fillRoundRect(cx - 9, cy - 16, 18, 32, 4, TFT_YELLOW);
      cv.fillRect(cx - 6, cy - 8, 12, 8, TFT_CYAN);
      cv.fillRect(cx - 12, cy - 12, 3, 8, TFT_WHITE);
      cv.fillRect(cx + 9, cy + 6, 3, 8, TFT_WHITE);
      break;
    case 1:   // 地鼠
      cv.fillEllipse(cx, cy + 12, 20, 7, c565(45, 28, 12));
      cv.fillCircle(cx, cy, 13, c565(150, 90, 40));
      cv.fillCircle(cx - 5, cy - 3, 2, TFT_BLACK);
      cv.fillCircle(cx + 5, cy - 3, 2, TFT_BLACK);
      cv.fillCircle(cx, cy + 3, 3, c565(255, 150, 150));
      break;
    case 2: {   // 磚塊
      uint32_t col[3] = { TFT_RED, TFT_ORANGE, TFT_YELLOW };
      for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) cv.fillRect(cx - 22 + c * 11, cy - 18 + r * 7, 10, 5, col[r]);
      cv.fillCircle(cx + 6, cy + 8, 3, TFT_WHITE);
      cv.fillRect(cx - 12, cy + 16, 24, 4, TFT_CYAN);
      break;
    }
    case 3: {   // 蛇
      int px[6] = { -16, -8, 0, 0, 8, 16 };
      int py[6] = { 8, 8, 8, 0, 0, 0 };
      for (int k = 0; k < 6; k++)
        cv.fillRoundRect(cx + px[k] - 4, cy + py[k] - 4, 8, 8, 2, k == 5 ? TFT_YELLOW : TFT_GREEN);
      cv.fillCircle(cx - 14, cy - 10, 4, TFT_RED);
      break;
    }
    case 4:   // Simon 四色塊
      cv.fillRoundRect(cx - 16, cy - 16, 14, 14, 3, TFT_RED);
      cv.fillRoundRect(cx + 2, cy - 16, 14, 14, 3, TFT_GREEN);
      cv.fillRoundRect(cx - 16, cy + 2, 14, 14, 3, TFT_YELLOW);
      cv.fillRoundRect(cx + 2, cy + 2, 14, 14, 3, TFT_BLUE);
      break;
    default:   // 水管和小鳥
      cv.fillRect(cx + 8, cy - 22, 11, 18, TFT_GREEN);
      cv.fillRect(cx + 8, cy + 8, 11, 16, TFT_GREEN);
      cv.fillCircle(cx - 8, cy, 8, TFT_YELLOW);
      cv.fillCircle(cx - 5, cy - 3, 2, TFT_BLACK);
      cv.fillRect(cx - 1, cy + 1, 6, 3, TFT_ORANGE);
      break;
  }
}

void tickMenu() {
  cv.fillScreen(TFT_BLACK);
  txt("CORE2 ARCADE", W / 2, 18, 2, TFT_YELLOW);
  cv.drawFastHLine(10, 34, W - 20, TFT_DARKGREY);

  for (int i = 0; i < NG; i++) {
    int x, y;
    tileRect(i, x, y);
    cv.fillRoundRect(x, y, TILE_W, TILE_H, 8, c565(24, 24, 32));
    cv.drawRoundRect(x, y, TILE_W, TILE_H, 8, gameColor(i));
    drawIcon(i, x + TILE_W / 2, y + 30);
    txt(games[i].name, x + TILE_W / 2, y + 62, 2, TFT_WHITE);
    char b[20];
    snprintf(b, sizeof(b), "BEST %lu", (unsigned long)best[i]);
    txt(b, x + TILE_W / 2, y + 77, 1, TFT_LIGHTGREY);
  }
  txt("Touch a game.   Push A to go back.", W / 2, 232, 1, TFT_DARKGREY);
  cv.pushSprite(0, 0);

  if (takeTap()) {
    for (int i = 0; i < NG; i++) {
      int x, y;
      tileRect(i, x, y);
      if (tapX >= x && tapX < x + TILE_W && tapY >= y && tapY < y + TILE_H) {
        cur = i;
        mode = READY;
        tapLatch = false;
        beep(900, 50);
        break;
      }
    }
  }
}

// ---------------------------------------------------------------
//  遊戲說明畫面 / 結束畫面
// ---------------------------------------------------------------
void tickReady() {
  cv.fillScreen(TFT_BLACK);
  txt(games[cur].name, W / 2, 40, 4, gameColor(cur));
  txt(games[cur].l1, W / 2, 96, 2, TFT_WHITE);
  txt(games[cur].l2, W / 2, 120, 2, TFT_WHITE);
  if (games[cur].readyExtra) games[cur].readyExtra();
  if ((millis() / 450) % 2 == 0) txt("TOUCH THE SCREEN TO START", W / 2, 152, 2, TFT_YELLOW);
  txt("Push A to go back to the menu.", W / 2, 232, 1, TFT_DARKGREY);
  cv.pushSprite(0, 0);
  if (takeTap()) startPlay();
}

void tickOver() {   // 畫面保留遊戲最後一格，疊上結果
  int bx0 = 40, by0 = 56, bw = W - 80, bh = 124;
  cv.fillRoundRect(bx0, by0, bw, bh, 10, TFT_BLACK);
  cv.drawRoundRect(bx0, by0, bw, bh, 10, TFT_WHITE);
  txt("GAME OVER", W / 2, by0 + 22, 2, TFT_RED);
  char b[32];
  snprintf(b, sizeof(b), "SCORE %lu", (unsigned long)score);
  txt(b, W / 2, by0 + 52, 2, TFT_WHITE);
  snprintf(b, sizeof(b), newBest ? "NEW BEST %lu!" : "BEST %lu", (unsigned long)best[cur]);
  txt(b, W / 2, by0 + 76, 2, newBest ? TFT_YELLOW : TFT_LIGHTGREY);
  txt("Touch: play again.   Push A: menu.", W / 2, by0 + 106, 1, TFT_LIGHTGREY);
  cv.pushSprite(0, 0);
  if (takeTap() && millis() - overAt > 500) startPlay();
}

// ---------------------------------------------------------------
//  首頁
// ---------------------------------------------------------------
void drawGamepadIcon(int cx, int cy) {
  cv.fillRoundRect(cx - 36, cy - 20, 72, 40, 16, TFT_DARKGREY);
  cv.fillRect(cx - 26, cy - 3, 18, 6, TFT_WHITE);
  cv.fillRect(cx - 20, cy - 9, 6, 18, TFT_WHITE);
  cv.fillCircle(cx + 14, cy + 5, 6, TFT_RED);
  cv.fillCircle(cx + 27, cy - 4, 6, TFT_BLUE);
}

void drawCard(int x, int y, int w, int h, uint32_t border) {
  cv.fillRoundRect(x, y, w, h, 10, c565(24, 24, 32));
  cv.drawRoundRect(x, y, w, h, 10, border);
}

// 電量：右上角的電池圖示 + 百分比（Core2 的電源晶片，M5Unified 讀取；每 2 秒更新一次）
void drawBattery() {
  static uint32_t t = 0;
  static int pct = -1;
  static bool chg = false;
  if (!t || millis() - t > 2000) {
    t = millis() | 1;
    int32_t v = M5.Power.getBatteryLevel();
    pct = (v < 0 || v > 100) ? -1 : (int)v;
    chg = (int)M5.Power.isCharging() == 1;  // 舊版 M5Unified 回傳 enum，新版回傳 bool
  }
  if (pct < 0) return;
  uint32_t col = chg ? TFT_GREEN : pct >= 40 ? TFT_WHITE : pct >= 15 ? TFT_ORANGE : TFT_RED;
  char b[8];
  snprintf(b, sizeof(b), "%d%%", pct);
  int x = W - 66, y = 14;
  cv.drawRoundRect(x, y, 20, 11, 2, col);
  cv.fillRect(x + 20, y + 3, 2, 5, col);
  if (chg) {
    cv.fillTriangle(x + 12, y + 1, x + 6, y + 6, x + 10, y + 6, TFT_YELLOW);
    cv.fillTriangle(x + 9, y + 5, x + 14, y + 5, x + 8, y + 10, TFT_YELLOW);
  } else {
    cv.fillRect(x + 2, y + 2, 16 * pct / 100, 7, col);
  }
  txt(b, W - 6, 14, 1, col, 2);
}

void tickHome() {
  cv.fillScreen(TFT_BLACK);
  txt("CORE2 ARCADE", W / 2, 20, 2, TFT_YELLOW);
  cv.drawFastHLine(10, 36, W - 20, TFT_DARKGREY);
  drawBattery();

  drawCard(8, 44, 148, 124, c565(240, 200, 0));
  drawGamepadIcon(82, 86);
  txt("GAMES", 82, 130, 3, TFT_WHITE);
  txt("6 games", 82, 154, 1, TFT_LIGHTGREY);

  drawCard(164, 44, 148, 124, c565(90, 190, 235));
  drawShipIcon(238, 86);
  txt("iPAD", 238, 130, 3, TFT_WHITE);
  txt("5 tilt games", 238, 154, 1, TFT_LIGHTGREY);

  txt("Touch a card.", W / 2, 200, 2, TFT_LIGHTGREY);
  cv.pushSprite(0, 0);

  if (takeTap()) {
    if (tapY >= 44 && tapY < 168 && tapX >= 8 && tapX < 156) {
      beep(900, 50);
      goMenu();
    } else if (tapY >= 44 && tapY < 168 && tapX >= 164 && tapX < 312) {
      beep(900, 50);
      spaceBegin();
    }
  }
}

// ---------------------------------------------------------------
//  setup / loop
// ---------------------------------------------------------------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(1);   // 確保是橫向
  W = M5.Display.width();
  H = M5.Display.height();

  cv.setColorDepth(8);
  cv.createSprite(W, H);
  randomSeed(micros());

  prefs.begin("arcade", false);
  volLevel = constrain((int)prefs.getUInt("vol", (VOLUME + 12) / 25), 0, 10);
  M5.Speaker.setVolume(volLevel * 25);
  for (int i = 0; i < NG; i++) {
    char k[8];
    snprintf(k, sizeof(k), "s%d", i);
    best[i] = prefs.getUInt(k, 0);
  }

  splashT0 = millis();
  mode = SPLASH;
}

void loop() {
  M5.update();
  pollInput();
  if (mode == SPACE) spaceFastPoll();      // iPad 遊戲：快速偵測「搖一搖」

  if (vibUntil && (int32_t)(millis() - vibUntil) >= 0) {
    M5.Power.setVibration(0);
    vibUntil = 0;
  }

  static uint32_t lastFrame = 0;
  if (millis() - lastFrame < 30) return;   // 約 33 FPS
  lastFrame = millis();

  // A 鍵 = 返回上一層
  switch (mode) {
    case READY: case PLAY: case OVER:
      if (takeBack()) { goMenu(); return; }
      break;
    case MENU:
      if (takeBack()) { goHome(); return; }
      break;
    case SPACE:
      if (takeBack() && !spaceLocked()) { spaceEnd(); goHome(); return; }   // 遊戲中 A 鍵停用
      break;
    default:
      backLatch = false;
      break;
  }
  if (mode != SPACE) {   // SPACE 模式裡 B = 歸零校正，由 tickSpace() 處理
    if (takeBtnB()) changeVol(-1);
    if (takeBtnC()) changeVol(+1);
  }

  switch (mode) {
    case SPLASH: tickSplash(); break;
    case HOME:   tickHome();   break;
    case MENU:   tickMenu();   break;
    case SPACE:  tickSpace();  break;
    case READY:  tickReady();  break;
    case PLAY:   games[cur].tick(); break;
    case OVER:   tickOver();   break;
  }

  if (volToastUntil) {
    if ((int32_t)(millis() - volToastUntil) >= 0) {
      volToastUntil = 0;
    } else {
      drawVolToast();
    }
  }
}
