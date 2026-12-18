#include "obd.h"
#include "obd_parse.h"
#include "../core/channels.h"
#include "../core/settings.h"
#include "../core/platform.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

// ---------------------------------------------------------------------------
// PID table. Several rows may feed the same channel: the first one the ECU
// supports wins (e.g. wide-band lambda 0x34 -> 0x24 -> commanded 0x44).
// Tier 0 = every cycle, tier 1 = two per cycle, tier 2 = one every 2nd cycle.
// ---------------------------------------------------------------------------
static constexpr uint8_t PID_ATRV = 0xFF;   // pseudo PID: adapter voltage

static float u8(const uint8_t* d) { return d[0]; }
static float u16(const uint8_t* d) { return d[0] * 256.0f + d[1]; }

struct PidDef {
  uint8_t pid;
  Ch ch;
  uint8_t tier;
  uint8_t bytes;
  float (*decode)(const uint8_t* d);
};

static const PidDef kPids[] = {
  {0x0C, Ch::RPM,        0, 2, [](const uint8_t* d) { return u16(d) / 4.0f; }},
  {0x0D, Ch::SPEED,      0, 1, [](const uint8_t* d) { return u8(d); }},
  {0x0B, Ch::MAP,        1, 1, [](const uint8_t* d) { return u8(d); }},
  {0x11, Ch::THROTTLE,   1, 1, [](const uint8_t* d) { return u8(d) * 100.0f / 255.0f; }},
  {0x34, Ch::LAMBDA,     1, 2, [](const uint8_t* d) { return u16(d) * 2.0f / 65536.0f; }},
  {0x24, Ch::LAMBDA,     1, 2, [](const uint8_t* d) { return u16(d) * 2.0f / 65536.0f; }},
  {0x44, Ch::LAMBDA,     1, 2, [](const uint8_t* d) { return u16(d) * 2.0f / 65536.0f; }},
  {0x04, Ch::LOAD,       1, 1, [](const uint8_t* d) { return u8(d) * 100.0f / 255.0f; }},
  {0x10, Ch::MAF,        1, 2, [](const uint8_t* d) { return u16(d) / 100.0f; }},
  {0x0E, Ch::TIMING,     1, 1, [](const uint8_t* d) { return u8(d) / 2.0f - 64.0f; }},
  {0x05, Ch::COOLANT,    2, 1, [](const uint8_t* d) { return u8(d) - 40.0f; }},
  {0x0F, Ch::IAT,        2, 1, [](const uint8_t* d) { return u8(d) - 40.0f; }},
  {0x5C, Ch::OIL_TEMP,   2, 1, [](const uint8_t* d) { return u8(d) - 40.0f; }},
  {0x06, Ch::STFT,       2, 1, [](const uint8_t* d) { return (u8(d) - 128.0f) * 100.0f / 128.0f; }},
  {0x07, Ch::LTFT,       2, 1, [](const uint8_t* d) { return (u8(d) - 128.0f) * 100.0f / 128.0f; }},
  {0x2F, Ch::FUEL_LEVEL, 2, 1, [](const uint8_t* d) { return u8(d) * 100.0f / 255.0f; }},
  {0x5E, Ch::FUEL_RATE,  2, 2, [](const uint8_t* d) { return u16(d) / 20.0f; }},
  {0x33, Ch::BARO,       2, 1, [](const uint8_t* d) { return u8(d); }},
  {0x46, Ch::AMBIENT,    2, 1, [](const uint8_t* d) { return u8(d) - 40.0f; }},
  {0x42, Ch::VOLTAGE,    2, 2, [](const uint8_t* d) { return u16(d) / 1000.0f; }},
  {PID_ATRV, Ch::VOLTAGE, 2, 0, nullptr},
};
static constexpr int kNumPids = sizeof(kPids) / sizeof(kPids[0]);

// ---------------------------------------------------------------------------
static ElmTransport* s_live = nullptr;
static ElmTransport* s_demo = nullptr;
static ElmTransport* s_t = nullptr;
static volatile bool s_wantDemo = false;
static volatile bool s_reqReadDtc = false, s_reqClearDtc = false, s_reqForget = false;

static PlatMutex* s_mx;
static ObdStatus s_status;

static uint8_t s_supported[32];
static bool s_isCan = false;
static bool s_countSuffix = true;

static int8_t s_active[kNumPids];
static uint8_t s_fails[kNumPids];
static int s_nActive = 0;
static int s_consecFail = 0;
static uint32_t s_reqCount = 0, s_reqWindowStart = 0;

static char s_buf[768];

// ---------------------------------------------------------------------------
void obd_get_status(ObdStatus* out) {
  PlatLock l(*s_mx);
  *out = s_status;
}

const char* obd_state_text(LinkState s) {
  switch (s) {
    case LinkState::IDLE:          return "IDLE";
    case LinkState::SCANNING:      return "SCANNING";
    case LinkState::CONNECTING:    return "CONNECTING";
    case LinkState::INIT_ELM:      return "ADAPTER INIT";
    case LinkState::SEARCHING_ECU: return "SEARCHING ECU";
    case LinkState::ONLINE:        return "ONLINE";
    case LinkState::NO_ECU:        return "IGNITION OFF";
    case LinkState::ERROR:         return "ERROR";
  }
  return "";
}

static void set_state(LinkState st, const char* err = nullptr) {
  PlatLock l(*s_mx);
  s_status.state = st;
  s_status.demo = (s_t == s_demo);
  if (err) snprintf(s_status.lastError, sizeof(s_status.lastError), "%s", err);
}

void obd_set_demo(bool demo) { s_wantDemo = demo; }
void obd_request_read_dtc() { s_reqReadDtc = true; }
void obd_request_clear_dtc() { s_reqClearDtc = true; }
void obd_request_forget_adapter() { s_reqForget = true; }

// ---------------------------------------------------------------------------
// ELM327 command / response
// ---------------------------------------------------------------------------
static void tidy_response(char* s, const char* cmd) {
  // Upper-case, CR -> LF, drop NULs and the prompt, strip an echoed command.
  int k = 0;
  for (int i = 0; s[i]; ++i) {
    char c = s[i];
    if (c == '>') break;
    if (c == '\r') c = '\n';
    if (c == 0) continue;
    s[k++] = (char)toupper((unsigned char)c);
  }
  s[k] = 0;
  size_t cl = strlen(cmd);
  char* p = s;
  while (*p == '\n' || *p == ' ') ++p;
  if (!strncmp(p, cmd, cl)) p += cl;
  while (*p == '\n' || *p == ' ') ++p;
  memmove(s, p, strlen(p) + 1);
  // trim tail
  k = (int)strlen(s);
  while (k > 0 && (s[k - 1] == '\n' || s[k - 1] == ' ')) s[--k] = 0;
}

// Sends `cmd` and waits for the '>' prompt. Returns response length or ElmErr.
static int elm_cmd(const char* cmd, char* out, size_t outLen, uint32_t timeoutMs) {
  char drain[64];
  while (s_t->read(drain, sizeof(drain)) > 0) {}

  char line[24];
  int n = snprintf(line, sizeof(line), "%s\r", cmd);
  if (!s_t->write(line, n)) return (int)ElmErr::TIMEOUT;

  size_t len = 0;
  out[0] = 0;
  uint32_t start = plat_millis();
  while (plat_millis() - start < timeoutMs) {
    if (!s_t->connected()) return (int)ElmErr::TIMEOUT;
    size_t got = s_t->read(out + len, outLen - 1 - len);
    if (got) {
      len += got;
      out[len] = 0;
      if (memchr(out, '>', len)) {
        tidy_response(out, cmd);
        s_reqCount++;
        return (int)strlen(out);
      }
      if (len >= outLen - 1) len = 0;   // runaway response: keep waiting for prompt
    } else {
      plat_delay(2);
    }
  }
  // Timed out: give the adapter a moment to finish, then flush.
  plat_delay(150);
  while (s_t->read(drain, sizeof(drain)) > 0) {}
  return (int)ElmErr::TIMEOUT;
}

static bool elm_init() {
  set_state(LinkState::INIT_ELM);
  // ATZ resets the chip (slow on clones). ATWS is a quicker warm start fallback.
  if (elm_cmd("ATZ", s_buf, sizeof(s_buf), 3000) < 0 && elm_cmd("ATWS", s_buf, sizeof(s_buf), 3000) < 0) {
    set_state(LinkState::ERROR, "Adapter not responding");
    return false;
  }
  plat_delay(300);
  const char* setup[] = {"ATE0", "ATL0", "ATS0", "ATH0", "ATAT1", "ATSP0"};
  for (const char* c : setup) {
    if (elm_cmd(c, s_buf, sizeof(s_buf), 1500) < 0) {
      set_state(LinkState::ERROR, "Adapter setup failed");
      return false;
    }
  }
  if (elm_cmd("ATI", s_buf, sizeof(s_buf), 1500) > 0) {
    PlatLock l(*s_mx);
    snprintf(s_status.elmVersion, sizeof(s_status.elmVersion), "%s", s_buf);
  }
  return true;
}

static void build_active_list() {
  s_nActive = 0;
  bool assigned[CH_COUNT] = {};
  for (int i = 0; i < kNumPids; ++i) {
    const PidDef& p = kPids[i];
    bool ok = p.pid == PID_ATRV ? true : obd_pid_supported(s_supported, p.pid);
    if (!ok || assigned[(int)p.ch]) continue;
    assigned[(int)p.ch] = true;
    if (p.pid != PID_ATRV) ch_set_supported(p.ch, true);
    s_fails[s_nActive] = 0;
    s_active[s_nActive++] = (int8_t)i;
  }
  LOGI("OBD: %d channels active", s_nActive);
}

static bool ecu_detect() {
  set_state(LinkState::SEARCHING_ECU);
  uint8_t d[8];
  // First request triggers the protocol search: allow plenty of time.
  int r = elm_cmd("0100", s_buf, sizeof(s_buf), 12000);
  if (r < 0 || obd_extract_pid(s_buf, 1, 0x00, d, 8) < 4) {
    set_state(LinkState::NO_ECU, r == (int)ElmErr::TIMEOUT ? "ECU timeout" : "No ECU response");
    return false;
  }
  memset(s_supported, 0, sizeof(s_supported));
  ch_reset_all();
  obd_apply_pid_bitmap(d, 0x00, s_supported);
  for (uint8_t base = 0x20; base <= 0x60; base += 0x20) {
    if (!obd_pid_supported(s_supported, base)) break;
    char cmd[8];
    snprintf(cmd, sizeof(cmd), "01%02X", base);
    if (elm_cmd(cmd, s_buf, sizeof(s_buf), 2000) > 0 && obd_extract_pid(s_buf, 1, base, d, 8) >= 4)
      obd_apply_pid_bitmap(d, base, s_supported);
  }

  s_isCan = false;
  if (elm_cmd("ATDPN", s_buf, sizeof(s_buf), 1000) > 0) {
    const char* p = s_buf;
    if (*p == 'A') ++p;          // "A6" = automatic, protocol 6
    int num = (int)strtol(p, nullptr, 16);
    s_isCan = num >= 6 && num <= 0xC;
  }
  s_countSuffix = g_settings.fastPoll && s_isCan;
  if (elm_cmd("ATDP", s_buf, sizeof(s_buf), 1000) > 0) {
    PlatLock l(*s_mx);
    const char* p = s_buf;
    if (!strncmp(p, "AUTO, ", 6)) p += 6;
    snprintf(s_status.protocol, sizeof(s_status.protocol), "%s", p);
  }
  if (elm_cmd("0902", s_buf, sizeof(s_buf), 3000) > 0) {
    char vin[18];
    if (obd_parse_vin(s_buf, s_isCan, vin)) {
      PlatLock l(*s_mx);
      memcpy(s_status.vin, vin, sizeof(vin));
    }
  }
  build_active_list();
  set_state(LinkState::ONLINE, "");
  return true;
}

// Polls one PID; failures are counted in s_consecFail.
static void poll_pid(int slot) {
  int idx = s_active[slot];
  if (idx < 0) return;
  const PidDef& p = kPids[idx];

  if (p.pid == PID_ATRV) {
    if (elm_cmd("ATRV", s_buf, sizeof(s_buf), 1000) > 0) {
      float v = strtof(s_buf, nullptr);
      if (v > 5 && v < 20) ch_set(Ch::VOLTAGE, v);
    }
    return;
  }

  char cmd[10];
  snprintf(cmd, sizeof(cmd), "01%02X%s", p.pid, s_countSuffix ? "1" : "");
  int r = elm_cmd(cmd, s_buf, sizeof(s_buf), 1200);
  if (r < 0) { s_consecFail++; return; }

  uint8_t d[8];
  int n = obd_extract_pid(s_buf, 1, p.pid, d, sizeof(d));
  if (n >= p.bytes) {
    ch_set(p.ch, p.decode(d));
    s_fails[slot] = 0;
    s_consecFail = 0;
    return;
  }
  if (n == (int)ElmErr::UNKNOWN_CMD && s_countSuffix) {
    LOGI("OBD: adapter rejects response-count suffix, disabling");
    s_countSuffix = false;
    return;
  }
  if (n == (int)ElmErr::NO_DATA || n == (int)ElmErr::PARSE) {
    if (++s_fails[slot] >= 5) {          // ECU claims support but never answers
      LOGI("OBD: dropping PID %02X", p.pid);
      ch_set_supported(p.ch, false);
      s_active[slot] = -1;
    }
  }
  s_consecFail++;
}

static void read_dtcs() {
  {
    PlatLock l(*s_mx);
    s_status.dtcBusy = true;
  }
  char codes[OBD_MAX_DTC][6];
  bool pending[OBD_MAX_DTC] = {};
  int n = 0;
  if (elm_cmd("03", s_buf, sizeof(s_buf), 4000) >= 0)
    n = obd_parse_dtcs(s_buf, 0x43, s_isCan, codes, OBD_MAX_DTC);
  if (elm_cmd("07", s_buf, sizeof(s_buf), 4000) >= 0) {
    char pc[OBD_MAX_DTC][6];
    int m = obd_parse_dtcs(s_buf, 0x47, s_isCan, pc, OBD_MAX_DTC);
    for (int i = 0; i < m && n < OBD_MAX_DTC; ++i) {
      bool dup = false;
      for (int k = 0; k < n; ++k) if (!strcmp(codes[k], pc[i])) dup = true;
      if (!dup) { strcpy(codes[n], pc[i]); pending[n++] = true; }
    }
  }
  bool mil = false;
  uint8_t d[8];
  if (elm_cmd("0101", s_buf, sizeof(s_buf), 2000) >= 0 && obd_extract_pid(s_buf, 1, 0x01, d, 8) >= 1)
    mil = d[0] & 0x80;

  PlatLock l(*s_mx);
  s_status.dtcCount = n;
  memcpy(s_status.dtc, codes, sizeof(codes));
  memcpy(s_status.dtcPending, pending, sizeof(pending));
  s_status.milOn = mil;
  s_status.dtcValid = true;
  s_status.dtcBusy = false;
}

static void handle_requests() {
  if (s_reqClearDtc) {
    s_reqClearDtc = false;
    elm_cmd("04", s_buf, sizeof(s_buf), 5000);
    s_reqReadDtc = true;
  }
  if (s_reqReadDtc) {
    s_reqReadDtc = false;
    read_dtcs();
  }
}

static bool transport_should_switch() {
  if (s_reqForget) {
    s_reqForget = false;
    g_settings.adapterAddr[0] = 0;
    settings_save();
    if (s_t == s_live) { s_t->disconnect(); return true; }
  }
  return (s_wantDemo ? s_demo : s_live) != s_t;
}

static void update_rate() {
  uint32_t now = plat_millis();
  if (now - s_reqWindowStart >= 1000) {
    PlatLock l(*s_mx);
    s_status.requestsPerSec = s_reqCount * 1000.0f / (now - s_reqWindowStart);
    s_status.rssi = s_t ? s_t->rssi() : 0;
    s_reqCount = 0;
    s_reqWindowStart = now;
  }
}

// Main poll loop; returns when the link or ECU is lost.
static void poll_loop() {
  int t1 = 0, t2 = 0;
  uint32_t cycle = 0;
  s_consecFail = 0;
  while (s_t->connected() && !transport_should_switch()) {
    ++cycle;
    for (int i = 0; i < s_nActive; ++i)
      if (s_active[i] >= 0 && kPids[s_active[i]].tier == 0) poll_pid(i);

    for (int k = 0, tries = 0; k < 2 && tries < s_nActive; ++tries) {
      t1 = (t1 + 1) % s_nActive;
      if (s_active[t1] >= 0 && kPids[s_active[t1]].tier == 1) { poll_pid(t1); ++k; }
    }
    if (cycle % 2 == 0) {
      for (int tries = 0; tries < s_nActive; ++tries) {
        t2 = (t2 + 1) % s_nActive;
        if (s_active[t2] >= 0 && kPids[s_active[t2]].tier == 2) { poll_pid(t2); break; }
      }
    }
    ch_update_derived(settings_stoich(), g_settings.displacementL, g_settings.volEff);
    handle_requests();
    update_rate();
    if (s_consecFail >= 8) {
      set_state(LinkState::NO_ECU, "ECU stopped responding");
      return;
    }
  }
}

void obd_worker_loop() {
  s_reqWindowStart = plat_millis();
  for (;;) {
    ElmTransport* want = s_wantDemo ? s_demo : s_live;
    if (s_t != want || !s_t) {
      if (s_t) s_t->disconnect();
      s_t = want;
      ch_reset_all();
      PlatLock l(*s_mx);
      ObdStatus fresh;
      fresh.demo = (s_t == s_demo);
      s_status = fresh;
    }
    if (!s_t) { plat_delay(500); continue; }

    if (transport_should_switch()) continue;

    if (!s_t->connected()) {
      set_state(LinkState::SCANNING);
      if (!s_t->connect()) { plat_delay(1500); continue; }
      PlatLock l(*s_mx);
      snprintf(s_status.adapter, sizeof(s_status.adapter), "%s", s_t->name());
    }
    if (!elm_init()) { s_t->disconnect(); plat_delay(2000); continue; }

    // Wait for the ECU (ignition on). Keep showing battery voltage meanwhile.
    while (s_t->connected() && !transport_should_switch()) {
      if (ecu_detect()) {
        poll_loop();
        if (!s_t->connected()) break;
      }
      if (elm_cmd("ATRV", s_buf, sizeof(s_buf), 1000) > 0) {
        float v = strtof(s_buf, nullptr);
        if (v > 5 && v < 20) ch_set(Ch::VOLTAGE, v);
      }
      handle_requests();
      update_rate();
      plat_delay(2500);
    }
    if (!s_t->connected()) set_state(LinkState::SCANNING, "Adapter disconnected");
  }
}

void obd_start(ElmTransport* live, ElmTransport* demo) {
  s_mx = new PlatMutex();
  s_live = live;
  s_demo = demo;
  s_wantDemo = g_settings.demoMode || !live;
  plat_start_task("obd", obd_worker_loop, 8192, 2);
}
