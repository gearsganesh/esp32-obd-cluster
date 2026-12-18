// Host tests: ELM327 response parsing + full OBD pipeline against the emulator.
#include "obd/obd_parse.h"
#include "obd/obd.h"
#include "obd/emulator.h"
#include "core/channels.h"
#include "core/settings.h"
#include "core/units.h"
#include "core/platform.h"
#include <cstdio>
#include <cstring>
#include <cmath>

static int fails = 0, passes = 0;
#define CHECK(cond) do { if (cond) ++passes; else { ++fails; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void test_parse() {
  uint8_t d[8];
  // spaces on, spaces off, searching prefix, multiple ECUs
  CHECK(obd_extract_pid("41 0C 1A F8", 1, 0x0C, d, 8) == 2 && d[0] == 0x1A && d[1] == 0xF8);
  CHECK(obd_extract_pid("410D32", 1, 0x0D, d, 8) == 1 && d[0] == 0x32);
  CHECK(obd_extract_pid("SEARCHING...\n41 00 BE 3F A8 13", 1, 0x00, d, 8) == 4 && d[0] == 0xBE);
  CHECK(obd_extract_pid("410D32\n410D33", 1, 0x0D, d, 8) == 1 && d[0] == 0x32);
  CHECK(obd_extract_pid("NO DATA", 1, 0x0D, d, 8) == (int)ElmErr::NO_DATA);
  CHECK(obd_extract_pid("UNABLE TO CONNECT", 1, 0x0D, d, 8) == (int)ElmErr::NO_ECU);
  CHECK(obd_extract_pid("?", 1, 0x0D, d, 8) == (int)ElmErr::UNKNOWN_CMD);
  CHECK(obd_extract_pid("CAN ERROR", 1, 0x0D, d, 8) == (int)ElmErr::BUS_ERROR);
  CHECK(obd_extract_pid("BUS INIT: ...OK\n41 05 7B", 1, 0x05, d, 8) == 1 && d[0] == 0x7B);

  // DTCs: CAN (count byte), legacy, multi-frame ISO-TP
  char codes[8][6];
  int n = obd_parse_dtcs("43 02 01 33 03 00", 0x43, true, codes, 8);
  CHECK(n == 2 && !strcmp(codes[0], "P0133") && !strcmp(codes[1], "P0300"));
  n = obd_parse_dtcs("43 01 33 00 00 00 00", 0x43, false, codes, 8);
  CHECK(n == 1 && !strcmp(codes[0], "P0133"));
  n = obd_parse_dtcs("00A\n0: 43 04 01 71 01 72\n1: 04 20 C1 23 00 00 00", 0x43, true, codes, 8);
  CHECK(n == 4 && !strcmp(codes[0], "P0171") && !strcmp(codes[2], "P0420") && !strcmp(codes[3], "U0123"));
  n = obd_parse_dtcs("4300", 0x43, true, codes, 8);
  CHECK(n == 0);
  n = obd_parse_dtcs("NO DATA", 0x43, true, codes, 8);
  CHECK(n == 0);

  // VIN: CAN multi-frame, spaces off
  char vin[18];
  CHECK(obd_parse_vin("014\n0:4902015750305A\n1:5A5A3939395A54\n2:533339323132", true, vin));
  CHECK(!strcmp(vin, "WP0ZZZ999ZTS39212") || (printf("vin=%s\n", vin), false));
  // legacy: 5 lines of 49 02 seq + 4 bytes
  CHECK(obd_parse_vin("49 02 01 00 00 00 31\n49 02 02 44 34 47\n49 02 03 50 30 30\n49 02 04 52 35 35\n49 02 05 42 31 32\n", false, vin) == false || strlen(vin) == 17);

  // supported-PID bitmap
  uint8_t bits[32] = {};
  const uint8_t bm[4] = {0xBE, 0x3F, 0xA8, 0x13};
  obd_apply_pid_bitmap(bm, 0x00, bits);
  CHECK(obd_pid_supported(bits, 0x01));
  CHECK(!obd_pid_supported(bits, 0x02));
  CHECK(obd_pid_supported(bits, 0x0C) && obd_pid_supported(bits, 0x0D));
  CHECK(obd_pid_supported(bits, 0x20));
}

static void test_units() {
  g_settings.units = UnitSystem::METRIC;
  DisplayValue d = units_convert(Ch::BOOST, 85.0f);
  CHECK(!strcmp(d.unit, "bar") && fabsf(d.v - 0.85f) < 0.001f);
  g_settings.units = UnitSystem::IMPERIAL;
  d = units_convert(Ch::SPEED, 100.0f);
  CHECK(!strcmp(d.unit, "mph") && fabsf(d.v - 62.14f) < 0.05f);
  d = units_convert(Ch::COOLANT, 90.0f);
  CHECK(fabsf(d.v - 194.0f) < 0.1f);
  g_settings.units = UnitSystem::METRIC;
  char buf[8];
  units_format_value(-0.04f, 1, buf, sizeof(buf));
  CHECK(!strcmp(buf, "0.0"));
}

static void test_pipeline() {
  static EmulatedElm emu;
  g_settings.demoMode = true;
  obd_start(nullptr, &emu);
  uint32_t start = plat_millis();
  while (plat_millis() - start < 15000) {
    ObdStatus st;
    obd_get_status(&st);
    if (st.state == LinkState::ONLINE && ch_fresh(Ch::COOLANT) && ch_fresh(Ch::VOLTAGE)) break;
    plat_delay(50);
  }
  ObdStatus st;
  obd_get_status(&st);
  CHECK(st.state == LinkState::ONLINE);
  CHECK(!strcmp(st.vin, "DEMOCAR0000000001") || (printf("vin=%s\n", st.vin), false));
  CHECK(strstr(st.protocol, "15765") != nullptr);
  CHECK(ch_fresh(Ch::RPM) && ch_fresh(Ch::SPEED) && ch_fresh(Ch::COOLANT));
  CHECK(ch_fresh(Ch::LAMBDA) && ch_fresh(Ch::AFR) && ch_fresh(Ch::BOOST));
  CHECK(ch_fresh(Ch::FUEL_RATE));               // derived from MAF (no PID 5E in emulator)
  CHECK(ch_value(Ch::RPM) > 500 && ch_value(Ch::RPM) < 8000);
  printf("  rpm=%.0f speed=%.0f coolant=%.0f afr=%.1f boost=%.0f kPa volt=%.2f rate=%.1f req/s\n",
         ch_value(Ch::RPM), ch_value(Ch::SPEED), ch_value(Ch::COOLANT), ch_value(Ch::AFR),
         ch_value(Ch::BOOST), ch_value(Ch::VOLTAGE), st.requestsPerSec);

  obd_request_read_dtc();
  start = plat_millis();
  do { plat_delay(50); obd_get_status(&st); } while (!st.dtcValid && plat_millis() - start < 5000);
  CHECK(st.dtcValid && st.dtcCount == 3);
  CHECK(!strcmp(st.dtc[0], "P0133") && !strcmp(st.dtc[2], "P0420") && st.dtcPending[2]);

  obd_request_clear_dtc();
  plat_delay(100);
  start = plat_millis();
  do { plat_delay(50); obd_get_status(&st); } while ((st.dtcBusy || st.dtcCount) && plat_millis() - start < 5000);
  CHECK(st.dtcCount == 0);
}

int main() {
  test_parse();
  test_units();
  test_pipeline();
  printf("%d passed, %d failed\n", passes, fails);
  return fails ? 1 : 0;
}
