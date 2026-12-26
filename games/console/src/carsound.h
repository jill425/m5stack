// ============================================================
//  賽車的聲音：即時合成，不使用錄音檔。
//  引擎（四缸）、變速箱、渦輪、放炮、輪胎打滑、碎石路。
//  這個檔案不讀硬體。它只產生 16-bit 的聲音資料。
// ============================================================
#pragma once
#include <math.h>
#include <stdint.h>

// ===== 可調參數（0 = 關閉）=====
static const float SND_ENGINE = 1.0f;
static const float SND_WHINE  = 0.10f;   // 變速箱的嘯叫
static const float SND_TURBO  = 0.45f;   // 渦輪和洩氣
static const float SND_POPS   = 1.0f;    // 收油時的放炮
static const float SND_TIRES  = 0.45f;   // 打滑和碎石
// ====================

class CarSound {
 public:
  static const int RATE = 16000;
  // 遊戲每一格更新這些數值
  volatile float rev = 0.12f;       // 0 到 1（紅線）
  volatile float speed = 0;         // 公尺／秒
  volatile bool  throttle = false, limiter = false, skid = false, gravel = false;
  volatile uint8_t upshifts = 0, downshifts = 0;   // 每次換檔加 1

  void init() {
    for (int i = 0; i < 256; i++) sine[i] = sinf(i * 6.2831853f / 256);
    // 一次點火的波形：很快的壓力上升，然後衰減的共鳴
    for (int i = 0; i < 256; i++) {
      float t = i / 256.0f;
      fire[i] = (expf(-5 * t) * sinf(6.2831853f * (2.2f * t + 0.1f)) + 0.55f * expf(-3 * t) * sinf(6.2831853f * 5 * t)
                 + 0.25f * sinf(6.2831853f * t)) * (1 - t);
    }
  }

  void render(int16_t* out, int n) {
    if (upSeen != upshifts)     { upSeen = upshifts;     blow = 1; pops = 0.10f; }
    if (downSeen != downshifts) { downSeen = downshifts; pops = 0.35f; }
    const float dt = 1.0f / RATE;
    bool thr = throttle, lim = limiter;
    if (wasThr && !thr) pops = fmaxf(pops, 0.45f);
    wasThr = thr;
    float rTarget = rev, spd = speed;
    float skT = skid ? 1.0f : 0.0f, grT = gravel ? 1.0f : 0.0f;
    for (int i = 0; i < n; i++) {
      r += (rTarget - r) * 0.0022f;                 // 讓音調平順
      load += ((thr ? 1.0f : 0.25f) - load) * 0.002f;
      float cutAmp = 1;
      if (lim) {                                     // 紅線斷油
        limPh += 17 * dt; if (limPh >= 1) limPh -= 1;
        if (limPh > 0.55f) cutAmp = 0.25f;
      }
      limA += (cutAmp - limA) * 0.02f;

      // ---- 引擎：1100 到 8000 轉，每轉點火 2 次 ----
      float rpm = 1100 + r * 6900;
      ph += rpm / 30.0f * dt;
      if (ph >= 1) { ph -= 1; cyl = (cyl + 1) & 3; jitter = 1 + 0.12f * noise(); }
      static const float CYL[4] = {1.0f, 0.78f, 0.93f, 0.70f};   // 每個汽缸不同，聲音才粗
      float e = look(fire, ph) * CYL[cyl] * jitter;
      float ph2 = (cyl + ph) * 0.25f;
      e += 0.35f * look(sine, ph2) + 0.22f * look(sine, frac(ph2 * 2));
      float w = noise();
      e += w * 0.16f * load * (0.4f + r);            // 進氣聲
      e *= (0.75f + 1.9f * load * (0.5f + 0.5f * r)) * limA;
      e = e / (1 + fabsf(e));                        // 失真，讓聲音變兇
      lp += (e - lp) * (0.28f + 0.45f * r * load);   // 油門越大越亮
      float y = lp * (0.45f + 0.35f * load) * SND_ENGINE;

      // ---- 變速箱：音調跟著車速 ----
      gearPh = frac(gearPh + (180 + spd * 27) * dt);
      y += look(sine, gearPh) * SND_WHINE * fminf(spd / 25, 1) * (0.4f + 0.6f * load);

      // ---- 渦輪 ----
      float spoolT = thr ? r * r : 0;
      spool += (spoolT - spool) * 0.00025f;
      turboPh = frac(turboPh + (1500 + spool * 2600) * dt);
      float hiss = w - hissLp; hissLp += (w - hissLp) * 0.35f;
      y += look(sine, turboPh) * 0.09f * spool * SND_TURBO;
      if (blow > 0.001f) { y += hiss * blow * 0.5f * SND_TURBO * (0.7f + 0.3f * look(sine, frac(blowPh += 28 * dt))); blow *= 0.99965f; }

      // ---- 放炮 ----
      if (pops > 0) {
        pops -= dt;
        if (r > 0.45f && (rng() & 2047) == 0) popA = 0.6f + 0.4f * fabsf(noise());
      }
      if (popA > 0.002f) { popLp += (w - popLp) * 0.45f; y += popLp * popA * 1.3f * SND_POPS; popA *= 0.9965f; }

      // ---- 輪胎和路面 ----
      sk += (skT - sk) * 0.001f; gr += (grT - gr) * 0.001f;
      if (sk > 0.01f) {
        skPh = frac(skPh + (840 + 90 * look(sine, frac(skWob += 7 * dt))) * dt);
        y += (look(sine, skPh) * 0.35f + look(sine, frac(skPh * 2)) * 0.2f + hiss * 0.35f) * sk * SND_TIRES;
      }
      if (gr > 0.01f) {
        grLp += (w - grLp) * 0.18f;
        if ((rng() & 255) == 0) stone = 1;
        stone *= 0.985f;
        y += (grLp * 1.1f + hiss * stone * 0.9f) * gr * fminf(spd / 12, 1) * SND_TIRES;
      }

      y = y / (1 + 0.35f * fabsf(y));
      hp += (y - hp) * 0.03f;                        // 去掉小喇叭放不出來的低音
      y = (y - hp) * 27000;
      out[i] = (int16_t)(y > 32000 ? 32000 : (y < -32000 ? -32000 : y));
    }
  }

 private:
  float sine[256], fire[256];
  float r = 0.12f, load = 0, ph = 0, limPh = 0, limA = 1, jitter = 1, lp = 0, hp = 0, gearPh = 0, spool = 0, turboPh = 0;
  float hissLp = 0, blow = 0, blowPh = 0, pops = 0, popA = 0, popLp = 0, sk = 0, gr = 0, skPh = 0, skWob = 0, grLp = 0, stone = 0;
  int cyl = 0;
  uint8_t upSeen = 0, downSeen = 0;
  bool wasThr = false;
  uint32_t seed = 2463534242u;
  uint32_t rng() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
  float noise() { return (int32_t)rng() * (1.0f / 2147483648.0f); }
  static float frac(float v) { return v - (int)v; }
  static float look(const float* t, float p) {
    float f = p * 256; int i = (int)f;
    return t[i & 255] + (t[(i + 1) & 255] - t[i & 255]) * (f - i);
  }
};
