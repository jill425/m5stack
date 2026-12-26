// ============================================================
//  iPad 連線：Wi-Fi 熱點 + 網頁（port 80）+ WebSocket（port 81）
//  全部的網路工作在另一個核心執行，所以 Wi-Fi 變慢時，遊戲不會停
// ============================================================
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <lwip/sockets.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include "racejson.h"
#include "web_files.h"

#define CAST_SSID "Core2-Games"
#define CAST_PASS "core2play"      // 至少 8 個字元

class Cast {
 public:
  bool connected() const { return open; }
  bool soundOn() const { return open && sound; }          // iPad 正在播放聲音
  bool running() const { return on; }
  int  devices() const { return on ? WiFi.softAPgetStationNum() : 0; }

  bool begin() {
    if (on) return true;
    WiFi.persistent(false);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(CAST_SSID, CAST_PASS)) return false;
    WiFi.setSleep(false);
    lock = xSemaphoreCreateMutex();
    for (int i = 0; i < WEB_FILE_COUNT; i++) {
      const WebFile& f = WEB_FILES[i];
      http.on(f.path, [this, &f]() {
        http.sendHeader("Content-Encoding", "gzip");
        http.sendHeader("Cache-Control", f.cache ? "max-age=604800" : "no-cache");
        http.send_P(200, f.mime, (const char*)f.data, f.len);
      });
    }
    http.on("/track", [this]() { sendTrack(); });
    http.onNotFound([this]() { http.sendHeader("Location", "/"); http.send(302, "text/plain", ""); });
    http.begin();
    ws.begin();
    ws.setNoDelay(true);
    on = xTaskCreatePinnedToCore([](void* p) { ((Cast*)p)->run(); }, "cast", 8192, this, 1, nullptr, 0) == pdPASS;
    return on;
  }

  // 遊戲呼叫。上一筆還沒傳出去時回傳 false，遊戲會留住 events，下次再傳。
  bool publish(const char* js) {
    if (!open || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    bool ok = !fresh;
    if (ok) { strlcpy(next, js, sizeof(next)); fresh = true; }
    xSemaphoreGive(lock);
    return ok;
  }

 private:
  WebServer http{80};
  WiFiServer ws{81};
  WiFiClient cli;
  SemaphoreHandle_t lock = nullptr;
  volatile bool on = false, open = false, sound = false, fresh = false;
  char next[CAST_MAX];
  uint8_t frame[CAST_MAX + 4];
  int frameLen = 0, framePos = 0;
  uint32_t lastRx = 0;

  void run() {
    for (;;) {
      http.handleClient();
      WiFiClient c = ws.accept();
      if (c) {
        cli.stop();
        open = sound = false;
        cli = c;
        cli.setNoDelay(true);
        frameLen = framePos = 0;
        fresh = false;
        lastRx = millis();
        open = handshake();
        if (!open) cli.stop();
      }
      if (open) {
        receive();
        transmit();
        if (open && (!cli.connected() || millis() - lastRx > 5000)) close();   // iPad 每秒報到一次
      }
      vTaskDelay(pdMS_TO_TICKS(3));
    }
  }
  void close() { cli.stop(); open = sound = false; }

  bool handshake() {
    char req[1200];
    int n = 0;
    uint32_t t0 = millis();
    while (millis() - t0 < 1500 && n < (int)sizeof(req) - 1) {
      if (!cli.available()) { delay(1); continue; }
      req[n++] = (char)cli.read();
      if (n >= 4 && !memcmp(req + n - 4, "\r\n\r\n", 4)) break;
    }
    req[n] = 0;
    const char* k = strcasestr(req, "Sec-WebSocket-Key:");
    if (!k) return false;
    k += 18;
    while (*k == ' ') k++;
    char key[80];
    int m = 0;
    while (*k > ' ' && m < 30) key[m++] = *k++;
    strcpy(key + m, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    unsigned char dig[20], b64[40];
    size_t bl = 0;
    mbedtls_sha1((const unsigned char*)key, strlen(key), dig);
    mbedtls_base64_encode(b64, sizeof(b64), &bl, dig, 20);
    b64[bl] = 0;
    cli.printf("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", (char*)b64);
    return true;
  }

  // 不等待：Wi-Fi 塞住時，剩下的下次再送
  void transmit() {
    if (framePos >= frameLen) {
      xSemaphoreTake(lock, portMAX_DELAY);
      int n = fresh ? strlen(next) : 0;
      frameLen = framePos = 0;
      if (n) {
        int h = 2;
        frame[0] = 0x81;
        if (n < 126) frame[1] = n;
        else { frame[1] = 126; frame[2] = n >> 8; frame[3] = n & 255; h = 4; }
        memcpy(frame + h, next, n);
        frameLen = h + n;
        fresh = false;
      }
      xSemaphoreGive(lock);
    }
    if (framePos < frameLen) {
      int r = send(cli.fd(), frame + framePos, frameLen - framePos, MSG_DONTWAIT);
      if (r > 0) framePos += r;
      else if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK) close();
    }
  }

  // iPad 傳來的訊息：h = 報到，s1／s0 = 聲音打開／關閉
  void receive() {
    while (open && cli.available() >= 6) {
      uint8_t op = cli.read() & 15, len = cli.read() & 127, mask[4], msg[126];
      if (len > 125) { close(); return; }
      if (cli.read(mask, 4) != 4) { close(); return; }
      uint32_t t0 = millis();
      while (cli.available() < len && millis() - t0 < 200) delay(1);
      if (len && cli.read(msg, len) != len) { close(); return; }
      for (int i = 0; i < len; i++) msg[i] ^= mask[i & 3];
      lastRx = millis();
      if (op == 8) { close(); return; }
      if (op == 1 && len >= 2 && msg[0] == 's') sound = msg[1] == '1';
    }
  }

  void sendTrack() {
    int st = constrain((int)http.arg("s").toInt(), 0, rally::NSTAGE - 1);
    rally::Race* r = new rally::Race();        // 只用來產生賽道，不影響進行中的比賽
    r->begin(st, rally::T_AUTO);
    String js;
    js.reserve(9000);
    trackJson(*r, [&js](const char* p) { js += p; });
    delete r;
    http.sendHeader("Cache-Control", "no-cache");
    http.send(200, "application/json", js);
  }
};
Cast cast;
