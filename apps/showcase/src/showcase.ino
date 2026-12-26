// ============================================================
//  CORE2 SHOWCASE  -  商品展示機（M5Stack Core2 v1.3）
//
//  把商品照片放在 microSD 卡的 /photos 資料夾，插進 Core2，
//  開機後左右滑動換照片，閒置一陣子會自動輪播。
//
//  照片規格：JPG（基本型，不要 progressive）、320x240、檔名用英文數字
//  照片會依檔名排序，想控制順序就用 01_xxx.jpg、02_xxx.jpg 這樣命名
//
//  操作：往左滑 = 下一張，往右滑 = 上一張
//        點螢幕左 1/3 = 上一張，點右 1/3 = 下一張
//        下方左邊觸控鍵 A = 上一張，右邊 C = 下一張
//
//  需要程式庫：M5Unified。開發板：M5Stack -> M5Core2
// ============================================================
#include <SD.h>          // 一定要在 M5Unified.h 之前，才能直接讀 SD 卡上的圖
#include <M5Unified.h>

// ===== 可調參數 =====
static const char*    PHOTO_DIR    = "/photos";
static const uint32_t AUTO_MS      = 5000;    // 自動換下一張的間隔（毫秒），0 = 不自動輪播
static const uint32_t IDLE_MS      = 15000;   // 有人操作後，閒置多久才恢復自動輪播
static const uint8_t  BRIGHTNESS   = 255;     // 螢幕亮度 0~255
static const bool     SHOW_COUNTER = true;    // 換圖後短暫顯示「3 / 12」
// ====================

static const int MAX_PHOTOS = 80;
String photos[MAX_PHOTOS];
int nPhotos = 0, idx = 0;
int W, H;

M5Canvas sprA(&M5.Display), sprB(&M5.Display);
M5Canvas* curS = &sprA;
M5Canvas* nxtS = &sprB;
bool useSprites = false;   // 有足夠記憶體時才做滑動動畫

uint32_t lastInput = 0, lastAdvance = 0, counterUntil = 0, lastRetry = 0;
bool ready = false;

// ---------------------------------------------------------------
bool initCard() {
  int cs = M5.getPin(m5::pin_name_t::sd_spi_cs);
  if (cs < 0) cs = GPIO_NUM_4;
  if (M5.hasSD()) {
    SPI.begin(M5.getPin(m5::pin_name_t::sd_spi_sclk), M5.getPin(m5::pin_name_t::sd_spi_miso),
              M5.getPin(m5::pin_name_t::sd_spi_mosi), cs);
  }
  return SD.begin(cs, SPI, 25000000);
}

bool scanPhotos() {
  nPhotos = 0;
  File dir = SD.open(PHOTO_DIR);
  if (!dir || !dir.isDirectory()) return false;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    if (f.isDirectory()) continue;
    String n = f.name();
    int s = n.lastIndexOf('/');
    if (s >= 0) n = n.substring(s + 1);
    if (n.startsWith(".")) continue;   // Mac 會產生 ._xxx.jpg 這種隱藏檔，略過
    String l = n;
    l.toLowerCase();
    if (!(l.endsWith(".jpg") || l.endsWith(".jpeg"))) continue;
    if (nPhotos < MAX_PHOTOS) photos[nPhotos++] = n;
  }
  dir.close();
  for (int i = 0; i < nPhotos - 1; i++)
    for (int j = i + 1; j < nPhotos; j++)
      if (strcasecmp(photos[j].c_str(), photos[i].c_str()) < 0) {
        String t = photos[i];
        photos[i] = photos[j];
        photos[j] = t;
      }
  return nPhotos > 0;
}

String pathOf(int i) { return String(PHOTO_DIR) + "/" + photos[i]; }

// 把第 i 張畫到 g（螢幕或畫布）。讀不到就畫錯誤訊息。
void renderTo(int i, lgfx::LGFXBase* g) {
  g->fillScreen(TFT_BLACK);
  if (!g->drawJpgFile(SD, pathOf(i).c_str(), 0, 0, W, H)) {
    g->setTextColor(TFT_WHITE);
    g->setTextDatum(middle_center);
    g->setTextSize(1);
    g->drawString("Cannot read:", W / 2, H / 2 - 10);
    g->drawString(photos[i].c_str(), W / 2, H / 2 + 6);
  }
}

void message(const char* l1, const char* l2) {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.setTextSize(2);
  M5.Display.drawString(l1, W / 2, H / 2 - 24);
  M5.Display.setTextSize(1);
  M5.Display.drawString(l2, W / 2, H / 2 + 10);
  M5.Display.setTextColor(TFT_DARKGREY);
  M5.Display.drawString("tap to retry", W / 2, H / 2 + 40);
}

void drawCounter() {
  if (!SHOW_COUNTER || nPhotos < 2) return;
  char b[16];
  snprintf(b, sizeof(b), "%d / %d", idx + 1, nPhotos);
  M5.Display.fillRoundRect(W - 62, H - 24, 56, 18, 8, TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextColor(TFT_WHITE);
  M5.Display.setTextSize(1);
  M5.Display.drawString(b, W - 34, H - 15);
  counterUntil = millis() + 1500;
}

void clearCounter() {
  counterUntil = 0;
  if (useSprites) curS->pushSprite(0, 0);
  else renderTo(idx, &M5.Display);
}

void goTo(int ni, int dir) {   // dir: +1 往下一張（新圖從右邊滑入）, -1 往上一張
  ni = (ni % nPhotos + nPhotos) % nPhotos;
  if (ni == idx) return;
  if (useSprites) {
    renderTo(ni, nxtS);
    const int steps = 8;
    for (int s = 1; s <= steps; s++) {
      float p = (float)s / steps;
      float e = 1.0f - (1.0f - p) * (1.0f - p);
      int off = (int)(e * W);
      curS->pushSprite(-dir * off, 0);
      nxtS->pushSprite(dir * (W - off), 0);
    }
    M5Canvas* t = curS;
    curS = nxtS;
    nxtS = t;
  } else {
    renderTo(ni, &M5.Display);
  }
  idx = ni;
  lastAdvance = millis();
  drawCounter();
}

bool loadAll() {
  if (!initCard()) { message("No SD card", "Insert a FAT32 microSD card"); return false; }
  if (!scanPhotos()) { message("No photos", "Put .jpg files in /photos"); return false; }
  idx = 0;
  if (useSprites) {
    renderTo(0, curS);
    curS->pushSprite(0, 0);
  } else {
    renderTo(0, &M5.Display);
  }
  lastAdvance = millis();
  drawCounter();
  return true;
}

// ---------------------------------------------------------------
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(1);   // 確保是橫向
  W = M5.Display.width();
  H = M5.Display.height();
  M5.Display.setBrightness(BRIGHTNESS);

  // 兩張 16 位元畫布各約 150KB，放在外部 PSRAM；配置失敗就退回無動畫模式
  sprA.setColorDepth(16);
  sprB.setColorDepth(16);
  sprA.setPsram(true);
  sprB.setPsram(true);
  useSprites = sprA.createSprite(W, H) && sprB.createSprite(W, H);
  if (!useSprites) {
    sprA.deleteSprite();
    sprB.deleteSprite();
  }

  ready = loadAll();
  lastRetry = millis();
}

void loop() {
  M5.update();
  uint32_t now = millis();
  auto t = M5.Touch.getDetail();

  if (!ready) {   // 沒卡或沒照片：點一下或每 3 秒重試
    if ((t.wasPressed() && t.y < H) || now - lastRetry > 3000) {
      lastRetry = now;
      ready = loadAll();
    }
    delay(20);
    return;
  }

  // 滑動 / 點擊
  static bool down = false;
  static int x0 = 0, lastX = 0;
  if (t.wasPressed() && t.y < H) {
    down = true;
    x0 = lastX = t.x;
    lastInput = now;
  } else if (down) {
    if (t.isPressed()) {
      lastX = t.x;
    } else {
      down = false;
      int dx = lastX - x0;
      lastInput = now;
      if (dx < -50) goTo(idx + 1, +1);
      else if (dx > 50) goTo(idx - 1, -1);
      else if (abs(dx) < 15) {
        if (x0 < W / 3) goTo(idx - 1, -1);
        else if (x0 > W * 2 / 3) goTo(idx + 1, +1);
      }
    }
  }

  if (M5.BtnA.wasPressed()) { lastInput = now; goTo(idx - 1, -1); }
  if (M5.BtnC.wasPressed()) { lastInput = now; goTo(idx + 1, +1); }

  // 自動輪播（有人操作後暫停，閒置夠久再恢復）
  if (AUTO_MS && nPhotos > 1 && now - lastAdvance >= AUTO_MS &&
      (lastInput == 0 || now - lastInput >= IDLE_MS)) {
    goTo(idx + 1, +1);
  }

  if (counterUntil && (int32_t)(now - counterUntil) >= 0) clearCounter();
  delay(10);
}
