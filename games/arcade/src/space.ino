// ---------------------------------------------------------------
//  SPACE：Core2 當體感手把，iPad（Safari）跑 3D 太空遊戲
//  Core2 開 Wi-Fi 熱點，同時提供遊戲網頁（web_files.h，含 Three.js）
//  傾斜角度用 WebSocket（port 81）每秒約 33 次傳給 iPad
//  iPad 傳回：hit = 被撞（Core2 震動）、boom = 擊碎隕石（嗶一聲）、s:分數、zero = 歸零
// ---------------------------------------------------------------
#include "web_files.h"

static const char *SPACE_SSID = "Core2-Space";
static const char *SPACE_PASS = "core2play";     // 至少 8 個字元
static const float SPACE_SMOOTH = 0.35f;          // 傾斜平滑：越大越直接，越小越穩

WebServer spaceHttp(80);
WiFiServer spaceWs(81);
WiFiClient wsCli;
bool wsOpen = false;
bool spaceOn = false;
// 傾斜：全部用「重力方向」向量計算，不管 Core2 平拿、直立（像方向盤）都能用
float gA[3] = { 0, 0, 1 };     // 平滑後的加速度
float g0[3] = { 0, 0, 1 };     // 歸零時的重力方向（＝正中間）
float vR[3] = { 1, 0, 0 };     // 往右傾時重力移動的方向（校正得到）
float vF[3] = { 0, 1, 0 };     // 前傾時重力移動的方向（校正得到）
bool calOK = false;
bool calIpadOK = false;         // iPad 按了「完成」（＝第 1 步點 Core2 螢幕）
uint8_t calStep = 0;           // 0 = 不在校正；1 拿好 → 2 右傾 → 3 回正 → 4 前傾
float calHold[3];
uint32_t calSince = 0;
float sLR = 0, sFB = 0;        // 目前左右／前後角度（度）

// 搖一搖：在 loop() 每 4ms 讀一次加速度，抓「用力甩」的瞬間，馬上通知 iPad
float SHAKE_G = 1.5f;                   // 超過幾倍重力算一次搖；iPad 會依難度送來（簡易 1.35 / 普通 1.5 / 困難 1.7）
uint32_t shakeCount = 0, shakeLastMs = 0, shakePollUs = 0;
bool shakeArmed = true;
float shakePeak = 0;                    // 兩次傳送之間最大的晃動量（給雪景球用）
// 搖的方向（搖鈴的困難／超級困難用）：甩出去的「第一下」加速度往哪邊
// 先學靜止時的重力 gRest，搖的時候 加速度－重力 = 手的加速度；第一次超過 DIR_G 的那一刻就是甩的方向
static const float DIR_G = .55f;
float gRest[3] = { 0, 0, 1 };
char lobeDir = 0, lastDir = '-';
uint32_t lobeMs = 0;

// 指向（像遙控器）：陀螺儀算「繞垂直軸轉了幾度」＝左右指向，雪球大戰瞄準用
// 超出範圍時會把中心一起推過去，所以轉回來就回到中間；B 歸零
float sYaw = 0;                         // 目前左右指向角度（度，往右＝正）
float yawSpan = 30;                     // iPad 依難度送來（ps:），準星到螢幕邊緣要轉幾度
float gyBias[3] = { 0, 0, 0 };          // 陀螺儀靜止時的偏移，靜止時慢慢學
uint32_t gyroUs = 0;

// 吹氣：只有「裝飾聖誕樹」會打開麥克風（Core2 的麥克風和喇叭不能同時用）
bool micOn = false;
int16_t micBuf[256];
int micLevel = 0;

// iPad 目前在玩哪一款（顯示在 Core2 螢幕上）
struct GameInfo { const char *id, *title, *l1, *l2, *l3; };
static const GameInfo GAMES_INFO[] = {
  { "menu",     "iPAD GAMES",     "Tilt left or right to select a game.", "Touch the screen to open the game.", "" },
  { "space",    "STAR DRIFT",     "Tilt Core2 to fly.", "Hold the screen to fire.", "" },
  { "sleigh",   "SLEIGH RUN",     "Tilt Core2 to move the sleigh.", "Touch the screen to drop a gift.", "" },
  { "bells",    "JINGLE SHAKE",   "Shake Core2 on the beat.", "Hard levels: shake in the arrow direction.", "" },
  { "snowball", "SNOWBALL FIGHT", "Point or tilt Core2 to aim.", "Touch the screen to throw.", "Hard levels: shake to make snowballs." },
  { "tree",     "XMAS TREE",      "Tilt Core2 to turn the tree.", "Touch the screen to hang an ornament.", "Shake for snow. Blow for lights." },
};
int sGame = 0;
uint32_t sScore = 0, sLastMsg = 0, sZeroToastUntil = 0;
bool sGameOver = false;
bool sPlaying = false;         // 遊戲進行中：Core2 的 A/B/C 鍵全部停用，避免誤觸
bool spaceLocked() { return sPlaying && wsOpen; }

// ---------- SHA-1 + Base64（只為了 WebSocket 握手，不依賴額外程式庫）----------
static uint32_t rol32(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
static void sha1(const uint8_t *msg, size_t len, uint8_t out[20]) {
  uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
  size_t total = ((len + 8) / 64 + 1) * 64;
  uint8_t blk[64];
  for (size_t off = 0; off < total; off += 64) {
    for (int i = 0; i < 64; i++) {
      size_t k = off + i;
      uint8_t b = 0;
      if (k < len) b = msg[k];
      else if (k == len) b = 0x80;
      else if (k >= total - 8) b = (uint8_t)(((uint64_t)len * 8) >> (8 * (total - 1 - k)));
      blk[i] = b;
    }
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (blk[4 * i] << 24) | (blk[4 * i + 1] << 16) | (blk[4 * i + 2] << 8) | blk[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6; }
      uint32_t t = rol32(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol32(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  for (int i = 0; i < 5; i++) {
    out[4 * i] = h[i] >> 24; out[4 * i + 1] = h[i] >> 16; out[4 * i + 2] = h[i] >> 8; out[4 * i + 3] = h[i];
  }
}
static String base64(const uint8_t *d, size_t n) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String o;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    o += T[(v >> 18) & 63];
    o += T[(v >> 12) & 63];
    o += i + 1 < n ? T[(v >> 6) & 63] : '=';
    o += i + 2 < n ? T[v & 63] : '=';
  }
  return o;
}

// ---------- 迷你 WebSocket 伺服器（一次一台 iPad）----------
// 不分大小寫找字串（HTTP 標頭名稱不分大小寫）
static const char *findNoCase(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  for (; *hay; hay++)
    if (strncasecmp(hay, needle, n) == 0) return hay;
  return nullptr;
}

static bool wsHandshake(WiFiClient &c) {
  char req[1024];
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 1500 && n < (int)sizeof(req) - 1) {   // 讀到空白行為止
    if (c.available()) {
      req[n++] = (char)c.read();
      if (n >= 4 && memcmp(req + n - 4, "\r\n\r\n", 4) == 0) break;
    } else {
      delay(1);
    }
  }
  req[n] = 0;
  const char *k = findNoCase(req, "Sec-WebSocket-Key:");
  if (!k) return false;
  k += 18;
  while (*k == ' ') k++;
  String key;
  while (*k && *k != '\r' && *k != '\n') key += *k++;
  key.trim();
  key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t dig[20];
  sha1((const uint8_t *)key.c_str(), key.length(), dig);
  String resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ";
  resp += base64(dig, 20);
  resp += "\r\n\r\n";
  c.print(resp);
  return true;
}

static void wsSend(const char *txt) {
  if (!wsOpen) return;
  size_t n = strlen(txt);
  if (n > 125) return;
  uint8_t buf[128];
  buf[0] = 0x81;               // FIN + 文字
  buf[1] = (uint8_t)n;
  memcpy(buf + 2, txt, n);
  if (wsCli.write(buf, n + 2) != n + 2) { wsCli.stop(); wsOpen = false; }
}

// ---------- 震動回饋：每種事件一種節奏 ----------
// 每一步 {強度 0~255, 毫秒}；強度 0 = 停一下
struct VibStep { uint8_t level; uint16_t ms; };
static const VibStep VIB_BOOM[]    = { {190, 45} };
static const VibStep VIB_BIGBOOM[] = { {255, 110}, {130, 90} };
static const VibStep VIB_GEM[]     = { {200, 35}, {0, 55}, {200, 35}, {0, 55}, {220, 60} };
static const VibStep VIB_HIT[]     = { {255, 260}, {0, 70}, {255, 160} };
static const VibStep VIB_OVER[]    = { {255, 500}, {160, 300}, {90, 350} };
static const VibStep VIB_TICK[]    = { {160, 60} };
static const VibStep VIB_PERFECT[] = { {255, 70} };
static const uint8_t SPACE_FIRE_RUMBLE = 95;   // 按住射擊時的輕微持續震動（0 = 關掉）
const VibStep *vibSeq = nullptr;
uint8_t vibLen = 0, vibIdx = 0;
uint32_t vibStepEnd = 0;
uint8_t vibNow = 0;

static void vibSet(uint8_t level) {
  if (level != vibNow) { M5.Power.setVibration(level); vibNow = level; }
}
// 用 template 寫：Arduino 不會替 template 產生函式宣告，才不會在 VibStep 定義前就用到它
template <size_t N> void vibPlay(const VibStep (&seq)[N]) {
  const uint8_t len = N;
  const VibStep *p = seq;
  if (vibSeq == VIB_HIT || vibSeq == VIB_OVER) {          // 被撞的震動不要被小事件蓋掉
    if (p != VIB_HIT && p != VIB_OVER) return;
  }
  vibSeq = p; vibLen = len; vibIdx = 0;
  vibSet(seq[0].level);
  vibStepEnd = millis() + seq[0].ms;
}
static void vibTick(bool firing) {
  if (vibSeq) {
    if ((int32_t)(millis() - vibStepEnd) >= 0) {
      if (++vibIdx >= vibLen) { vibSeq = nullptr; }
      else { vibSet(vibSeq[vibIdx].level); vibStepEnd = millis() + vibSeq[vibIdx].ms; }
    }
  }
  if (!vibSeq) vibSet(firing ? SPACE_FIRE_RUMBLE : 0);
}

// ---------- 向量小工具 ----------
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float norm3(float *v) {
  float n = sqrtf(dot3(v, v));
  if (n > 1e-6f) { v[0] /= n; v[1] /= n; v[2] /= n; }
  return n;
}
static float orthoTo(float *v, const float *n) {   // 去掉 v 在 n 方向的成分後正規化，回傳剩下的長度
  float d = dot3(v, n);
  v[0] -= d * n[0]; v[1] -= d * n[1]; v[2] -= d * n[2];
  return norm3(v);
}
static float angDeg(const float *a, const float *b) {
  float d = dot3(a, b) / sqrtf(dot3(a, a) * dot3(b, b) + 1e-9f);
  return acosf(constrain(d, -1.0f, 1.0f)) * 57.2958f;
}
static void gNow(float *out) { memcpy(out, gA, sizeof(gA)); norm3(out); }

// B 鍵或 iPad 歸零：目前的拿法 = 正中間，左右／前後方向維持校正結果
static void spaceRezero() {
  sYaw = 0;
  gNow(g0);
  orthoTo(vR, g0);
  orthoTo(vF, g0);
  orthoTo(vF, vR);
}
static void spaceSaveCal() {
  float buf[9];
  memcpy(buf, g0, 12); memcpy(buf + 3, vR, 12); memcpy(buf + 6, vF, 12);
  prefs.putBytes("spcal", buf, sizeof(buf));
}
static void spaceLoadCal() {
  float buf[9];
  calOK = prefs.getBytes("spcal", buf, sizeof(buf)) == sizeof(buf);
  if (calOK) { memcpy(g0, buf, 12); memcpy(vR, buf + 3, 12); memcpy(vF, buf + 6, 12); }
}
// 等傾斜超過 18 度、而且停住 0.4 秒
static bool calTiltHeld() {
  float g[3]; gNow(g);
  if (angDeg(g, calHold) > 3) { memcpy(calHold, g, sizeof(g)); calSince = millis(); return false; }
  return angDeg(g, g0) > 18 && millis() - calSince > 400;
}
static void calTick(bool tap) {
  float g[3]; gNow(g);
  if (calIpadOK) { tap = true; calIpadOK = false; }
  if (calStep == 1 && tap) {
    memcpy(g0, g, sizeof(g)); memcpy(calHold, g, sizeof(g)); calSince = millis();
    calStep = 2; vibPlay(VIB_TICK);
  } else if (calStep == 2 && calTiltHeld()) {
    memcpy(vR, g, sizeof(g));
    if (orthoTo(vR, g0) > .2f) { calStep = 3; vibPlay(VIB_TICK); }
  } else if (calStep == 3 && angDeg(g, g0) < 8) {
    calStep = 4; memcpy(calHold, g, sizeof(g)); calSince = millis();
  } else if (calStep == 4 && calTiltHeld()) {
    memcpy(vF, g, sizeof(g));
    orthoTo(vF, g0);
    if (orthoTo(vF, vR) > .5f) {          // 前後要和左右不同方向，不然重來
      calStep = 0; calOK = true; spaceSaveCal(); vibPlay(VIB_GEM);
    } else {
      calStep = 3; buzz(300);
    }
  }
}

static void onIpadMsg(const char *m) {
  sLastMsg = millis();
  if (!strcmp(m, "hit")) vibPlay(VIB_HIT);
  else if (!strcmp(m, "boom")) vibPlay(VIB_BOOM);
  else if (!strcmp(m, "bigboom")) vibPlay(VIB_BIGBOOM);
  else if (!strcmp(m, "gem")) vibPlay(VIB_GEM);
  else if (!strcmp(m, "over")) { sGameOver = true; sPlaying = false; vibPlay(VIB_OVER); }
  else if (!strcmp(m, "start")) { sGameOver = false; sPlaying = true; vibPlay(VIB_TICK); }
  else if (!strcmp(m, "zero")) { spaceRezero(); if (calOK) spaceSaveCal(); sZeroToastUntil = millis() + 1000; vibPlay(VIB_TICK); }
  // 校正方向改由 iPad 操作：cal＝開始，calok＝第 1 步「拿好了」，calx＝取消（還原上次的校正）
  else if (!strcmp(m, "cal")) { calStep = 1; vibPlay(VIB_TICK); }
  else if (!strcmp(m, "calok")) calIpadOK = true;
  else if (!strcmp(m, "calx")) { if (calOK) { spaceLoadCal(); calStep = 0; } }
  else if (!strcmp(m, "tick")) vibPlay(VIB_TICK);
  else if (!strcmp(m, "perfect")) vibPlay(VIB_PERFECT);
  else if (!strcmp(m, "mic:1")) spaceMic(true);
  else if (!strcmp(m, "mic:0")) spaceMic(false);
  else if (m[0] == 'g' && m[1] == ':') {
    for (int i = 0; i < (int)(sizeof(GAMES_INFO) / sizeof(GAMES_INFO[0])); i++)
      if (!strcmp(m + 2, GAMES_INFO[i].id)) sGame = i;
    sScore = 0; sGameOver = false;
    sPlaying = (sGame == 5);           // 聖誕樹沒有開始／結束，一進去就算遊戲中；回 iPad 選單就解鎖
    if (sGame != 5) spaceMic(false);
  }
  else if (m[0] == 's' && m[1] == 'g' && m[2] == ':') SHAKE_G = constrain((float)atof(m + 3), 1.2f, 2.5f);
  else if (m[0] == 'p' && m[1] == 's' && m[2] == ':') yawSpan = constrain((float)atof(m + 3), 10.0f, 60.0f);
  else if (m[0] == 's' && m[1] == ':') sScore = strtoul(m + 2, nullptr, 10);
}

// 麥克風開關：開麥克風前要先關喇叭，關掉後再把喇叭和音量還原
void spaceMic(bool on) {
  if (on == micOn) return;
  if (on) {
    M5.Speaker.end();
    micOn = M5.Mic.begin();
  } else {
    M5.Mic.end();
    M5.Speaker.begin();
    M5.Speaker.setVolume(volLevel * 25);
    micOn = false;
  }
  micLevel = 0;
}

// 吹氣強度 0~100：取一小段聲音的音量（去掉直流），吹氣是很大的寬頻雜音
static void micTick() {
  if (!micOn) return;
  if (M5.Mic.isRecording()) return;            // 上一段還沒錄完
  int64_t sum = 0;
  for (int i = 0; i < 256; i++) sum += micBuf[i];
  int mean = sum / 256;
  int64_t sq = 0;
  for (int i = 0; i < 256; i++) { int v = micBuf[i] - mean; sq += (int64_t)v * v; }
  float rms = sqrtf((float)sq / 256);
  int lv = constrain((int)(rms / 40.0f), 0, 100);
  micLevel = lv > micLevel ? lv : (micLevel * 3 + lv) / 4;   // 上升快、下降慢
  M5.Mic.record(micBuf, 256, 16000);           // 錄下一段（背景進行）
}

// 手的加速度 → L／R／U／D（用校正時記下的方向：vR 是往右傾時重力跑去的方向＝Core2 的左邊，所以要反過來）
static char shakeDirOf(const float *hd) {
  float r = -dot3(hd, vR);
  float u = dot3(hd, g0) / sqrtf(dot3(g0, g0) + 1e-6f);
  if (fabsf(r) >= fabsf(u)) return r > 0 ? 'R' : 'L';
  return u > 0 ? 'U' : 'D';
}

// loop() 每圈都會呼叫：每 4ms 讀一次加速度，抓搖一搖
void spaceFastPoll() {
  uint32_t us = micros();
  if (us - shakePollUs < 4000) return;
  shakePollUs = us;
  float ax, ay, az;
  M5.Imu.getAccel(&ax, &ay, &az);
  float g = sqrtf(ax * ax + ay * ay + az * az);
  float dyn = fabsf(g - 1.0f);
  if (dyn > shakePeak) shakePeak = dyn;

  // 指向：陀螺儀（度/秒）扣掉偏移，投影到「歸零時的上方」＝水平轉動的速度
  float gx, gy, gz;
  M5.Imu.getGyro(&gx, &gy, &gz);
  float dt = gyroUs ? (us - gyroUs) * 1e-6f : 0;
  gyroUs = us;
  if (dt > .05f) dt = .05f;
  float w[3] = { gx - gyBias[0], gy - gyBias[1], gz - gyBias[2] };
  if (dyn < .03f && fabsf(w[0]) + fabsf(w[1]) + fabsf(w[2]) < 2.5f) {   // 幾乎靜止：慢慢學偏移（約 2 秒）
    gyBias[0] += (gx - gyBias[0]) * .002f;
    gyBias[1] += (gy - gyBias[1]) * .002f;
    gyBias[2] += (gz - gyBias[2]) * .002f;
  }
  float rate = -dot3(w, g0) / sqrtf(dot3(g0, g0) + 1e-6f);   // 往右轉＝正
  if (fabsf(rate) < 1.0f) rate = 0;                          // 抖動不算
  if (!calStep) sYaw = constrain(sYaw + rate * dt, -yawSpan, yawSpan);
  // 搖的方向
  float a[3] = { ax, ay, az };
  float hd[3] = { ax - gRest[0], ay - gRest[1], az - gRest[2] };
  float hm = sqrtf(dot3(hd, hd));
  if (hm < .12f) for (int i = 0; i < 3; i++) gRest[i] += (a[i] - gRest[i]) * .03f;   // 拿著不動：學重力
  if (lobeDir && millis() - lobeMs > 300) lobeDir = 0;                               // 太久沒變成一次「搖」就忘掉
  if (shakeArmed && !lobeDir && hm > DIR_G) { lobeDir = shakeDirOf(hd); lobeMs = millis(); }
  if (shakeArmed && g > SHAKE_G && millis() - shakeLastMs > 160) {
    shakeArmed = false;
    shakeLastMs = millis();
    shakeCount++;
    lastDir = lobeDir ? lobeDir : shakeDirOf(hd);
    lobeDir = 0;
    char b[32];
    snprintf(b, sizeof(b), "{\"k\":%lu,\"d\":\"%c\"}", (unsigned long)shakeCount, lastDir);
    wsSend(b);                                  // 馬上送，節奏遊戲才準
  } else if (!shakeArmed && g < SHAKE_G - .3f) {
    shakeArmed = true;
  }
}

// 讀 iPad 傳來的訊框（iPad → Core2 一定有遮罩）
static void wsPoll() {
  while (wsOpen && wsCli.available() >= 2) {
    uint8_t h0 = wsCli.read(), h1 = wsCli.read();
    uint8_t op = h0 & 0x0F;
    uint32_t len = h1 & 0x7F;
    if (len == 126) { len = (wsCli.read() << 8) | wsCli.read(); }
    else if (len == 127) { wsCli.stop(); wsOpen = false; return; }   // 不會有這麼大的訊息
    uint8_t mask[4] = { 0, 0, 0, 0 };
    if (h1 & 0x80) for (int i = 0; i < 4; i++) mask[i] = wsCli.read();
    char msg[64];
    uint32_t got = 0;
    uint32_t t0 = millis();
    while (got < len && millis() - t0 < 200) {
      int b = wsCli.read();
      if (b < 0) { delay(1); continue; }
      b ^= mask[got & 3];
      if (got < sizeof(msg) - 1) msg[got] = (char)b;
      got++;
    }
    msg[got < sizeof(msg) - 1 ? got : sizeof(msg) - 1] = 0;
    if (op == 0x8) { wsCli.stop(); wsOpen = false; return; }          // 關閉
    if (op == 0x9) {                                                   // ping -> pong
      uint8_t pong[2] = { 0x8A, 0 };
      wsCli.write(pong, 2);
    } else if (op == 0x1) {
      onIpadMsg(msg);
    }
  }
}

// ---------- 網頁 ----------
static void sendGz(const char *type, const uint8_t *data, size_t len, bool cache) {
  spaceHttp.sendHeader("Content-Encoding", "gzip");
  spaceHttp.sendHeader("Cache-Control", cache ? "max-age=86400" : "no-cache");
  spaceHttp.send_P(200, type, (const char *)data, len);
}

void spaceBegin() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SPACE_SSID, SPACE_PASS);
  static bool routes = false;   // 路由只註冊一次
  if (!routes) {
    routes = true;
    for (int i = 0; i < WEB_FILE_COUNT; i++) {   // 網頁、共用程式、Three.js 全部從 web_files.h 來
      spaceHttp.on(WEB_FILES[i].path, [i]() {
        const WebFile &f = WEB_FILES[i];
        sendGz(f.mime, f.data, f.len, f.cache);
      });
    }
    spaceHttp.onNotFound([]() {
      spaceHttp.sendHeader("Location", "http://192.168.4.1/");
      spaceHttp.send(302, "text/plain", "");
    });
  }
  spaceHttp.begin();
  spaceWs.begin();
  spaceOn = true;
  wsOpen = false;
  sScore = 0;
  sGameOver = false;
  sPlaying = false;
  spaceLoadCal();
  sGame = 0;
  shakeCount = 0;
  calStep = calOK ? 0 : 1;      // 第一次玩先校正方向
  mode = SPACE;
  tapLatch = false;
  btnBLatch = btnCLatch = false;
}

void spaceEnd() {
  if (!spaceOn) return;
  if (wsOpen) wsCli.stop();
  wsOpen = false;
  spaceWs.end();
  spaceHttp.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  vibSeq = nullptr;
  vibSet(0);
  spaceMic(false);
  spaceOn = false;
}

// 太空船小圖示（首頁卡片用）
void drawShipIcon(int cx, int cy) {
  cv.fillTriangle(cx, cy - 26, cx - 12, cy + 14, cx + 12, cy + 14, TFT_WHITE);
  cv.fillTriangle(cx - 12, cy + 2, cx - 34, cy + 20, cx - 12, cy + 16, c565(90, 190, 235));
  cv.fillTriangle(cx + 12, cy + 2, cx + 34, cy + 20, cx + 12, cy + 16, c565(90, 190, 235));
  cv.fillCircle(cx, cy - 6, 5, c565(90, 190, 235));
  cv.fillTriangle(cx - 7, cy + 14, cx + 7, cy + 14, cx, cy + 28, TFT_ORANGE);
}

void tickSpace() {
  // 1. 網路
  spaceHttp.handleClient();
  WiFiClient nc = spaceWs.available();
  if (nc) {
    if (wsHandshake(nc)) {
      if (wsOpen) wsCli.stop();          // 新的 iPad 取代舊的
      wsCli = nc;
      wsCli.setNoDelay(true);
      wsOpen = true;
      sLastMsg = millis();
      beep(1000, 60);
    } else {
      nc.stop();
    }
  }
  if (wsOpen && !wsCli.connected()) { wsOpen = false; spaceMic(false); }
  wsPoll();

  // 2. 傾斜：加速度平滑 → 和校正的方向比較，算出左右／前後角度
  float ax, ay, az;
  M5.Imu.getAccel(&ax, &ay, &az);
  gA[0] += (ax - gA[0]) * SPACE_SMOOTH;
  gA[1] += (ay - gA[1]) * SPACE_SMOOTH;
  gA[2] += (az - gA[2]) * SPACE_SMOOTH;
  bool fire = touching;                   // 按住螢幕 = 射擊
  bool tap = takeTap();                   // 點一下 = 遊戲結束後重新開始
  bool btnB = takeBtnB();
  takeBtnC();                                       // C 不用了：校正方向改在 iPad 上做
  if (spaceLocked()) btnB = false;                  // 遊戲中 B 不作用
  if (calStep) {
    calTick(tap);
    fire = tap = false;
  } else {
    float g[3]; gNow(g);
    float up = dot3(g, g0);
    sLR = atan2f(dot3(g, vR), up) * 57.2958f;   // 往右傾 = 正
    sFB = atan2f(dot3(g, vF), up) * 57.2958f;   // 前傾 = 正
    if (btnB) {                           // B = 歸零（用目前的拿法當正中間）
      spaceRezero();
      spaceSaveCal();
      sZeroToastUntil = millis() + 1000;
      vibPlay(VIB_TICK);
    }
  }
  float rr = calStep ? 0 : sLR, pp = calStep ? 0 : sFB;
  vibTick(fire && wsOpen && !sGameOver);

  micTick();
  // c：校正第幾步（0＝沒在校正）；ca：校正時離起點傾斜了幾度（iPad 畫進度用）
  float ca = 0;
  if (calStep >= 2) { float g[3]; gNow(g); ca = angDeg(g, g0); }
  char msg[140];
  snprintf(msg, sizeof(msg), "{\"r\":%.1f,\"p\":%.1f,\"w\":%.1f,\"f\":%d,\"t\":%d,\"c\":%d,\"ca\":%.0f,\"a\":%.2f,\"b\":%d}",
           rr, pp, calStep ? 0 : sYaw, fire ? 1 : 0, tap ? 1 : 0, calStep, ca, shakePeak, micOn ? micLevel : -1);
  shakePeak = 0;
  wsSend(msg);

  if (calStep) { drawCal(); return; }

  // 3. Core2 螢幕：遊戲名稱、操作說明、分數、傾斜指示
  const GameInfo &gi = GAMES_INFO[sGame];
  cv.fillScreen(TFT_BLACK);
  txt(gi.title, W / 2, 14, 2, c565(90, 190, 235));
  cv.drawFastHLine(10, 28, W - 20, TFT_DARKGREY);
  char b[48];
  int conn = WiFi.softAPgetStationNum();
  if (wsOpen) {
    if (sGame == 0) {
      txt("The iPad is connected.", W / 2, 46, 2, TFT_GREEN);
      txt("Select a game on the iPad.", W / 2, 68, 1, TFT_LIGHTGREY);
    } else {
      snprintf(b, sizeof(b), sGameOver ? "GAME OVER  %lu" : "SCORE %lu", (unsigned long)sScore);
      txt(b, W / 2, 46, 2, sGameOver ? TFT_ORANGE : TFT_WHITE);
    }
    if (sGameOver) {                       // 結束後只能在 iPad 上選「再玩一次」或「挑戰更難」
      txt("The game is over.", W / 2, 84, 1, TFT_WHITE);
      txt("Touch a button on the iPad to continue.", W / 2, 98, 1, TFT_YELLOW);
    } else {
      txt(gi.l1, W / 2, 84, 1, TFT_WHITE);
      txt(gi.l2, W / 2, 98, 1, TFT_WHITE);
      txt(gi.l3, W / 2, 112, 1, TFT_WHITE);
    }
  } else {
    txt("1. Connect the iPad to this Wi-Fi:", 12, 38, 1, TFT_LIGHTGREY, 1);
    snprintf(b, sizeof(b), "%s  /  %s", SPACE_SSID, SPACE_PASS);
    txt(b, 24, 50, 2, TFT_WHITE, 1);
    txt("2. Open this address in Safari:", 12, 72, 1, TFT_LIGHTGREY, 1);
    txt("192.168.4.1", 24, 84, 2, TFT_YELLOW, 1);
    snprintf(b, sizeof(b), conn ? "The iPad is on Wi-Fi. Open Safari." : "No iPad is connected.");
    txt(b, W / 2, 110, 1, TFT_DARKGREY);
  }
  // 姿態指示：圓圈中的點跟著傾斜移動
  int cx = W / 2, cy = 172, R = 40;
  cv.drawCircle(cx, cy, R, TFT_DARKGREY);
  cv.drawFastHLine(cx - R, cy, 2 * R, TFT_DARKGREY);
  cv.drawFastVLine(cx, cy - R, 2 * R, TFT_DARKGREY);
  int dx = constrain((int)(rr / 35.0f * R), -R, R), dy = constrain((int)(pp / 35.0f * R), -R, R);
  bool shaking = millis() - shakeLastMs < 200;
  cv.fillCircle(cx + dx, cy + dy, shaking ? 11 : 7, fire ? TFT_RED : shaking ? TFT_YELLOW : c565(90, 190, 235));
  snprintf(b, sizeof(b), "L/R %+.0f", rr);
  txt(b, 14, 150, 1, TFT_LIGHTGREY, 1);
  snprintf(b, sizeof(b), "F/B %+.0f", pp);
  txt(b, 14, 164, 1, TFT_LIGHTGREY, 1);
  snprintf(b, sizeof(b), "shakes %lu  %c", (unsigned long)shakeCount, lastDir);
  txt(b, 14, 178, 1, TFT_LIGHTGREY, 1);
  if (micOn) {                                    // 吹氣音量條
    txt("MIC", 14, 194, 1, TFT_GREEN, 1);
    cv.drawRect(40, 194, 52, 8, TFT_DARKGREY);
    cv.fillRect(41, 195, micLevel / 2, 6, micLevel > 50 ? TFT_YELLOW : TFT_GREEN);
  }
  if (spaceLocked()) {
    txt("Buttons are off", W - 14, 150, 1, TFT_ORANGE, 2);
    txt("during a game.", W - 14, 164, 1, TFT_ORANGE, 2);
  } else {
    txt("B = set level", W - 14, 150, 1, TFT_LIGHTGREY, 2);
  }
  if (sZeroToastUntil && millis() < sZeroToastUntil) txt("LEVEL SET", cx, cy - R - 10, 1, TFT_YELLOW);
  txt(spaceLocked() ? "A/B/C are off. Go to the iPad menu to unlock." : "Push A to go back. Wi-Fi goes off.", W / 2, 230, 1, TFT_DARKGREY);
  cv.pushSprite(0, 0);
}

// 校正畫面
void drawCal() {
  cv.fillScreen(TFT_BLACK);
  txt("SET THE DIRECTION", W / 2, 14, 2, c565(90, 190, 235));
  cv.drawFastHLine(10, 28, W - 20, TFT_DARKGREY);
  char b[24];
  int n = calStep == 1 ? 1 : calStep <= 2 ? 2 : 3;
  snprintf(b, sizeof(b), "STEP %d / 3", n);
  txt(b, W / 2, 46, 1, TFT_LIGHTGREY);
  uint32_t hi = TFT_YELLOW;
  switch (calStep) {
    case 1:
      txt("Hold Core2 in your", W / 2, 84, 2, TFT_WHITE);
      txt("play position.", W / 2, 108, 2, TFT_WHITE);
      txt("Touch DONE on the iPad.", W / 2, 140, 2, hi);
      txt("You can also touch this screen.", W / 2, 168, 1, TFT_LIGHTGREY);
      break;
    case 2:
      txt("Tilt RIGHT", W / 2, 96, 3, hi);
      txt("Tilt 30 degrees. Do not move.", W / 2, 132, 1, TFT_WHITE);
      cv.fillTriangle(W / 2 + 70, 180, W / 2 + 40, 165, W / 2 + 40, 195, hi);
      cv.fillRect(W / 2 - 50, 176, 90, 8, hi);
      break;
    case 3:
      txt("Go back to center.", W / 2, 110, 2, TFT_WHITE);
      break;
    case 4:
      txt("Tilt FORWARD", W / 2, 90, 3, hi);
      txt("Move the top edge away from you.", W / 2, 124, 1, TFT_WHITE);
      txt("Do not move.", W / 2, 140, 1, TFT_WHITE);
      break;
  }
  txt("Do the steps on the iPad.   Push A to go back.", W / 2, 230, 1, TFT_DARKGREY);
  cv.pushSprite(0, 0);
}
