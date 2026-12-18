// ESP32 OBD-II instrument cluster
//   ELM327 (BLE) -> OBD worker task (core 0) -> channel table -> LVGL UI (core 1)
#include <Arduino.h>
#include "lvgl.h"
#include "core/settings.h"
#include "hal/display_hal.h"
#include "obd/obd.h"
#include "obd/ble_transport.h"
#include "obd/emulator.h"
#include "ui/ui.h"
#include "core/channels.h"
#include <ctype.h>
#include <string.h>

static BleElmTransport s_ble;
static EmulatedElm s_demo;

void setup() {
  Serial.begin(115200);
  settings_load();

  DisplayInfo di = display_init();
  Serial.printf("Display %s %dx%d%s, free heap %u\n", di.boardName, (int)di.width, (int)di.height,
                di.round ? " round" : "", (unsigned)ESP.getFreeHeap());

  obd_start(&s_ble, &s_demo);

  UiHooks hooks;
  hooks.setBrightness = display_set_brightness;
  hooks.calibrateTouch = di.touchNeedsCal ? display_calibrate_touch : nullptr;
  hooks.boardName = di.boardName;
  ui_init(di.width, di.height, di.round, hooks);
  Serial.printf("UI ready, free heap %u\n", (unsigned)ESP.getFreeHeap());
}

// Line commands on the USB serial port, so a host (the Raspberry Pi) can drive
// the cluster on the bench:  DEMO 0|1   PAGE n   STATUS   HELP
static void serial_console() {
  static char line[32];
  static uint8_t n = 0;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch != '\n' && ch != '\r') {
      if (n < sizeof(line) - 1) line[n++] = ch;
      continue;
    }
    if (!n) continue;
    line[n] = 0;
    n = 0;
    for (char* p = line; *p; ++p) *p = (char)toupper((unsigned char)*p);
    if (!strncmp(line, "DEMO ", 5)) {
      bool on = line[5] == '1';
      g_settings.demoMode = on;
      settings_save();
      obd_set_demo(on);
      Serial.printf("OK demo %d\n", on);
    } else if (!strncmp(line, "PAGE ", 5)) {
      int i = atoi(line + 5);
      if (i >= 0 && i < ui_page_count()) { ui_show_page(i); Serial.printf("OK page %d\n", i); }
      else Serial.printf("ERR page 0-%d\n", ui_page_count() - 1);
    } else if (!strncmp(line, "TOUCHLOG ", 9)) {
      display_touch_log(line[9] == '1');
      Serial.printf("OK touchlog %d\n", line[9] == '1');
    } else if (!strcmp(line, "TOUCHCAL")) {
      display_touch_info();
    } else if (!strcmp(line, "CAL")) {
      Serial.println("OK calibrating: tap the arrow in each corner");
      display_calibrate_touch();
      display_touch_info();
    } else if (!strcmp(line, "STATUS")) {
      ObdStatus st;
      obd_get_status(&st);
      Serial.printf("STATUS fw %s link %s demo %d rpm %.0f speed %.0f coolant %.0f volts %.1f heap %u\n",
                    FW_VERSION, obd_state_text(st.state), (int)st.demo, ch_value(Ch::RPM, -1),
                    ch_value(Ch::SPEED, -1), ch_value(Ch::COOLANT, -1), ch_value(Ch::VOLTAGE, -1),
                    (unsigned)ESP.getFreeHeap());
    } else {
      Serial.println("ERR commands: DEMO 0|1, PAGE n, STATUS, TOUCHLOG 0|1, TOUCHCAL, CAL");
    }
  }
}

void loop() {
  uint32_t idle = lv_timer_handler();
  ui_update();
  serial_console();
  delay(idle < 5 ? idle : 5);
}
