#include "emulator.h"
#include "../core/platform.h"
#include "../core/settings.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static const uint8_t kSupported[] = {0x01, 0x04, 0x05, 0x06, 0x07, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
                                     0x10, 0x11, 0x20, 0x24, 0x2F, 0x33, 0x40, 0x42, 0x44, 0x46, 0x5C};
static const float kRpmPerKmh[6] = {118, 68, 47, 36.5f, 29.5f, 24.5f};
static const float kGearAccel[6] = {4.4f, 3.0f, 2.1f, 1.55f, 1.2f, 0.95f};
static const char kVin[] = "DEMOCAR0000000001";

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float frand() { return (float)rand() / (float)RAND_MAX * 2.0f - 1.0f; }

bool EmulatedElm::connect() {
  plat_delay(600);  // pretend to scan + connect
  connected_ = true;
  inLen_ = outLen_ = outPos_ = 0;
  lastStep_ = plat_millis();
  return true;
}

bool EmulatedElm::write(const char* s, size_t n) {
  if (!connected_) return false;
  for (size_t i = 0; i < n; ++i) {
    char c = s[i];
    if (c == '\r') {
      in_[inLen_] = 0;
      process(in_);
      inLen_ = 0;
    } else if (c != ' ' && c != '\n' && inLen_ < (int)sizeof(in_) - 1) {
      in_[inLen_++] = (c >= 'a' && c <= 'z') ? c - 32 : c;
    }
  }
  return true;
}

size_t EmulatedElm::read(char* buf, size_t max) {
  if (outPos_ >= outLen_ || (int32_t)(plat_millis() - readyAt_) < 0) return 0;
  size_t n = (size_t)(outLen_ - outPos_);
  if (n > max) n = max;
  memcpy(buf, out_ + outPos_, n);
  outPos_ += (int)n;
  return n;
}

void EmulatedElm::respond(const char* s) {
  outLen_ = snprintf(out_, sizeof(out_), "%s\r\r>", s);
  outPos_ = 0;
}

void EmulatedElm::respondBytes(const uint8_t* b, int n) {
  char tmp[128];
  int k = 0;
  for (int i = 0; i < n; ++i)
    k += snprintf(tmp + k, sizeof(tmp) - k, spaces_ ? "%02X " : "%02X", b[i]);
  if (spaces_ && k) tmp[k - 1] = 0;
  respond(tmp);
}

void EmulatedElm::stepModel() {
  uint32_t now = plat_millis();
  float dt = clampf((now - lastStep_) / 1000.0f, 0, 0.25f);
  lastStep_ = now;
  t_ += dt;

  // Scripted drive, 68 s loop: idle, full-throttle launch, cruise, overtake,
  // coast (fuel cut), town cruise, brake to a stop.
  float u = fmodf(t_, 68.0f), thr = 0, brk = 0;
  if (u < 4)       { brk = 0.3f; }
  else if (u < 14) { thr = 1.0f; }
  else if (u < 30) { thr = clampf(0.22f + (105 / 3.6f - v_) * 0.15f, 0, 0.7f); }
  else if (u < 36) { thr = 0.7f; }
  else if (u < 44) { thr = 0; }
  else if (u < 55) { thr = clampf(0.18f + (70 / 3.6f - v_) * 0.15f, 0, 0.6f); }
  else             { brk = u < 63 ? 0.6f : 0.3f; }
  throttle_ += (thr - throttle_) * clampf(dt * 6, 0, 1);
  brake_ = brk;

  float kmh = v_ * 3.6f;
  float shiftAt = throttle_ > 0.9f ? g_settings.shiftRpm * 0.99f : 2300.0f;
  if (gear_ < 6 && kmh * kRpmPerKmh[gear_ - 1] > shiftAt) gear_++;
  if (gear_ > 1 && kmh * kRpmPerKmh[gear_ - 1] < 1150) gear_--;

  float target = fmaxf(kmh * kRpmPerKmh[gear_ - 1], 820);
  if (gear_ == 1 && kmh < 14) target = fmaxf(target, 850 + throttle_ * 2900);   // clutch slip
  rpm_ += (target - rpm_) * clampf(dt * 10, 0, 1);

  float spool = clampf((rpm_ - 1700) / 1500, 0, 1);
  boost_ += (throttle_ * 1.25f * spool - boost_) * clampf(dt * 2.2f, 0, 1);

  float torque = 0.7f + 0.3f * sinf(clampf((rpm_ - 1500) / 5200, 0, 1) * 3.14159f);
  float accel = throttle_ * kGearAccel[gear_ - 1] * torque * (0.65f + 0.35f * fmaxf(boost_, 0) / 1.25f)
              - 0.00042f * v_ * v_ - 0.12f - brake_ * 7.5f;
  v_ = fmaxf(0, v_ + accel * dt);

  float load = throttle_ * (0.6f + 0.4f * spool);
  coolant_ += ((88 + load * 6) - coolant_) * dt * 0.025f;
  oil_ += ((96 + load * 10) - oil_) * dt * 0.012f;

  float lt = 1.0f + frand() * 0.015f;
  if (throttle_ > 0.85f) lt = 0.83f;
  else if (throttle_ < 0.03f && rpm_ > 1300) lt = 1.9f;          // overrun fuel cut
  lambda_ += (lt - lambda_) * clampf(dt * 5, 0, 1);
  fuel_ = fmaxf(5, fuel_ - dt * 0.003f);
  noise_ = frand();
}

bool EmulatedElm::pidData(uint8_t pid, uint8_t* d, int* n) {
  float kmh = v_ * 3.6f;
  float mapKpa = boost_ > 0.03f ? 101 + boost_ * 100 : 28 + throttle_ * 73;
  float load = clampf(throttle_ * 100 * (0.7f + 0.3f * clampf((rpm_ - 1700) / 1500, 0, 1)) + 18, 0, 100);
  float maf = mapKpa * 1.6f * 0.85f * (rpm_ / 120.0f) * 1000.0f / (287.05f * 310.0f);
  auto put16 = [&](float v) { int x = (int)clampf(v, 0, 65535); d[0] = x >> 8; d[1] = x & 0xFF; *n = 2; };
  auto put8 = [&](float v) { d[0] = (uint8_t)clampf(v + 0.5f, 0, 255); *n = 1; };

  // Supported-PID bitmaps
  if ((pid & 0x1F) == 0 && pid <= 0x60) {
    memset(d, 0, 4);
    for (uint8_t p : kSupported)
      if (p > pid && p <= pid + 32) d[(p - pid - 1) >> 3] |= 0x80 >> ((p - pid - 1) & 7);
    *n = 4;
    return true;
  }
  switch (pid) {
    case 0x01: d[0] = dtcCleared_ ? 0x00 : 0x02; d[1] = 0x07; d[2] = 0xE5; d[3] = 0x00; *n = 4; return true;
    case 0x04: put8(load * 2.55f); return true;
    case 0x05: put8(coolant_ + 40); return true;
    case 0x06: put8(128 + (lambda_ > 1.5f ? 0 : noise_ * 4) * 1.28f); return true;
    case 0x07: put8(128 + 2.3f * 1.28f); return true;
    case 0x0B: put8(mapKpa); return true;
    case 0x0C: put16(rpm_ * 4 + noise_ * 20); return true;
    case 0x0D: put8(kmh); return true;
    case 0x0E: put8((12 + rpm_ / 450 - fmaxf(boost_, 0) * 9 + 64) * 2); return true;
    case 0x0F: put8(27 + fmaxf(boost_, 0) * 12 + 40); return true;
    case 0x10: put16(maf * 100); return true;
    case 0x11: put8(throttle_ * 255); return true;
    case 0x24: put16(lambda_ * 32768); d[2] = 0x80; d[3] = 0x00; *n = 4; return true;
    case 0x2F: put8(fuel_ * 2.55f); return true;
    case 0x33: put8(101); return true;
    case 0x42: put16((14.15f + noise_ * 0.05f) * 1000); return true;
    case 0x44: put16((throttle_ > 0.85f ? 0.83f : 1.0f) * 32768); return true;
    case 0x46: put8(24 + 40); return true;
    case 0x5C: put8(oil_ + 40); return true;
  }
  return false;
}

void EmulatedElm::process(const char* cmd) {
  stepModel();
  uint32_t now = plat_millis();
  readyAt_ = now + 28;   // typical CAN round trip through a BLE adapter

  if (!strncmp(cmd, "AT", 2)) {
    const char* a = cmd + 2;
    readyAt_ = now + 12;
    if (!strcmp(a, "Z") || !strcmp(a, "WS")) { readyAt_ = now + 350; respond("\rELM327 v1.5"); }
    else if (!strcmp(a, "I")) respond("ELM327 v1.5");
    else if (!strcmp(a, "RV")) { char b[16]; snprintf(b, sizeof(b), "%.1fV", rpm_ > 500 ? 14.2f : 12.5f); respond(b); }
    else if (!strcmp(a, "DPN")) respond("A6");
    else if (!strcmp(a, "DP")) respond("AUTO, ISO 15765-4 (CAN 11/500)");
    else if (!strcmp(a, "S0")) { spaces_ = false; respond("OK"); }
    else if (!strcmp(a, "S1")) { spaces_ = true; respond("OK"); }
    else respond("OK");
    return;
  }

  char c[16];
  snprintf(c, sizeof(c), "%s", cmd);
  size_t len = strlen(c);
  if (len == 5 && !strncmp(c, "01", 2)) c[4] = 0;   // response-count suffix

  if (!strcmp(c, "03")) {
    if (dtcCleared_) respond("4300");
    else { const uint8_t b[] = {0x43, 0x02, 0x01, 0x33, 0x03, 0x00}; respondBytes(b, 6); }
    return;
  }
  if (!strcmp(c, "07")) {
    if (dtcCleared_) respond("4700");
    else { const uint8_t b[] = {0x47, 0x01, 0x04, 0x20}; respondBytes(b, 4); }
    return;
  }
  if (!strcmp(c, "04")) { dtcCleared_ = true; respond("44"); return; }
  if (!strcmp(c, "0902")) {
    readyAt_ = now + 80;
    uint8_t p[20] = {0x49, 0x02, 0x01};
    memcpy(p + 3, kVin, 17);
    char tmp[160];
    int k = snprintf(tmp, sizeof(tmp), "014");
    for (int f = 0, i = 0; i < 20; ++f) {
      k += snprintf(tmp + k, sizeof(tmp) - k, "\r%d:", f);
      for (int j = 0; j < (f == 0 ? 6 : 7) && i < 20; ++j, ++i)
        k += snprintf(tmp + k, sizeof(tmp) - k, spaces_ ? " %02X" : "%02X", p[i]);
    }
    respond(tmp);
    return;
  }
  if (len >= 4 && !strncmp(c, "01", 2)) {
    uint8_t pid = (uint8_t)strtol(c + 2, nullptr, 16);
    uint8_t buf[8] = {0x41, pid};
    int n = 0;
    if (pidData(pid, buf + 2, &n)) respondBytes(buf, n + 2);
    else respond("NO DATA");
    return;
  }
  respond("?");
}
