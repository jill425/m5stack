// ============================================================
//  M5Stack Unit Joystick2（I2C 位址 0x63，接在 Core2 的 Port A）
//  暫存器資料來自官方的 M5Unit-Joystick2 程式庫。不需要另外安裝它。
// ============================================================
#pragma once
#include <M5Unified.h>
#include "stickmap.h"

class Joystick2 {
 public:
  static const uint8_t  ADDR = 0x63;
  static const uint32_t FREQ = 400000;
  int  rawX = 0, rawY = 0;    // 大約 -4096 到 4096，中間是 0
  bool pressed = false;

  void begin() { M5.Ex_I2C.begin(); }

  // 讀一次。連續失敗 3 次才算沒有連線。
  bool read() {
    uint8_t d[4], b;
    if (M5.Ex_I2C.readRegister(ADDR, 0x50, d, 4, FREQ) && M5.Ex_I2C.readRegister(ADDR, 0x20, &b, 1, FREQ)) {
      rawX = (int16_t)(d[0] | (d[1] << 8));
      rawY = (int16_t)(d[2] | (d[3] << 8));
      pressed = (b == 0);     // 0 = 按下
      fails = 0;
    } else {
      if (fails < 3) fails++;
      if (fails >= 3) { rawX = rawY = 0; pressed = false; color = 0xFFFFFFFF; }
    }
    return connected();
  }
  bool connected() const { return fails < 3; }

  void led(uint32_t rgb) {    // 0xRRGGBB。顏色沒變時不傳送。
    if (rgb == color || !connected()) return;
    uint8_t d[4] = {(uint8_t)rgb, (uint8_t)(rgb >> 8), (uint8_t)(rgb >> 16), 0};
    if (M5.Ex_I2C.writeRegister(ADDR, 0x30, d, 4, FREQ)) color = rgb;
  }

 private:
  int fails = 3;
  uint32_t color = 0xFFFFFFFF;
};
