// ============================================================
//  傳給 iPad 的資料。這個檔案不讀硬體。
//  castJson：比賽的狀態，每秒大約 40 次
//  trackJson：賽道的形狀，每場比賽讀一次
// ============================================================
#pragma once
#include <stdio.h>
#include "rally.h"

static const int CAST_MAX = 1500;

struct CastView {
  int mode = 0, stage = 0, step = 0, vol = 0;
  bool newBest = false, joy = false, assist = false;
  float best = 0;
  uint32_t events = 0;
};

// iPad 的換檔圖：1 = H 型，0 = 上下，2 = 自動
inline int gearView(rally::Trans t) { return t == rally::T_HGATE ? 1 : t == rally::T_SEQ ? 0 : 2; }

inline bool castJson(char* b, size_t n, const rally::Race& r, const rally::Input& in, const CastView& v) {
  int flags = (in.brake ? 1 : 0) | (r.throttle() ? 2 : 0) | (r.limiter() ? 4 : 0) | (r.skidding() ? 8 : 0) |
              (r.offroad() ? 16 : 0) | (r.sweet() ? 32 : 0) | (r.boosting() ? 64 : 0) | (r.limping() ? 128 : 0);
  float d = 0;
  bool hasD = r.splitDelta(d);
  int len = snprintf(b, n,
    "{\"gm\":0,\"jy\":%d,\"as\":%d,\"m\":%d,\"st\":%d,\"h\":%d,\"ph\":%d,\"p\":%.2f,\"x\":%.3f,\"v\":%.2f,\"g\":%d,\"r\":%.3f,\"e\":%d,\"t\":%.2f,"
    "\"s\":%.2f,\"sx\":%.2f,\"sy\":%.2f,\"f\":%d,\"ev\":%lu,\"l\":%d,\"pf\":%d,\"sk\":%d,\"md\":%d,\"b\":%.2f,\"nb\":%d,"
    "\"q\":%d,\"vo\":%d,\"d\":%.2f,\"hd\":%d,\"msg\":\"%s\"}",
    v.joy, v.assist, v.mode, v.stage, gearView(r.trans), (int)r.phase, r.position(), r.x, r.v, r.gear, r.rev, (int)r.engine, r.time,
    in.steer, in.sx, in.sy, flags, (unsigned long)v.events, r.lightsOn(), r.perfects, r.streak, r.medal(), v.best, v.newBest,
    v.step, v.vol, d, hasD, r.message());
  return len > 0 && len < (int)n;
}

// out 是一個函式：out(const char*)，每次傳一小段
template <class Out> void trackJson(const rally::Race& r, Out out) {
  char b[120];
  const rally::StageInfo& s = r.info();
  snprintf(b, sizeof(b), "{\"name\":\"%s\",\"n\":%d,\"gold\":%.1f,\"silver\":%.1f,\"bronze\":%.1f,\"len\":%.1f,\"curve\":[",
           s.name, s.segs, s.gold, s.silver, s.bronze, r.length());
  out(b);
  for (int i = 0; i < s.segs; i++) { snprintf(b, sizeof(b), i ? ",%d" : "%d", (int)lroundf(r.curveAt(i) * 1000)); out(b); }
  out("],\"hy\":[");
  for (int i = 0; i < s.segs; i++) { snprintf(b, sizeof(b), i ? ",%d" : "%d", (int)lroundf(r.heightAt(i) * 100)); out(b); }
  out("],\"co\":[");
  for (int i = 0; i < r.corners(); i++) {
    const rally::Corner& c = r.corner(i);
    snprintf(b, sizeof(b), "%s[%d,%d,%d,%d]", i ? "," : "", c.from, c.to, c.dir, c.gear);
    out(b);
  }
  out("]}");
}
