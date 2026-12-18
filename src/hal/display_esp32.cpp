// LVGL <-> LovyanGFX glue: draw buffers, DMA flush, touch input, backlight
// and resistive-touch calibration. Board specifics live in src/board/.
#ifdef ARDUINO
#include "display_hal.h"
#include "../board/board.h"
#include "../core/settings.h"
#include <Arduino.h>
#include <esp_heap_caps.h>

static LGFX lcd;
static lv_display_t* s_disp = nullptr;

static void flush_cb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  int32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
  // LVGL renders native-endian RGB565; rgb565_t tells LovyanGFX to byte-swap for the panel.
  // Outside a startWrite() block the transfer has finished when this returns,
  // so the buffer is free again and the bus is released for touch reads.
  lcd.pushImageDMA(a->x1, a->y1, w, h, (const lgfx::rgb565_t*)px);
  lv_display_flush_ready(d);
}

static volatile bool s_touchLog = false;

static void touch_cb(lv_indev_t*, lv_indev_data_t* data) {
  uint16_t x, y;
  if (s_touchLog) {
    static uint32_t last = 0;
    lgfx::touch_point_t raw;
    if (millis() - last > 100 && lcd.getTouchRaw(&raw, 1)) {
      last = millis();
      uint16_t mx = 0, my = 0;
      bool m = lcd.getTouch(&mx, &my);
      Serial.printf("TOUCH raw %d %d z %d -> %s %d %d\n", raw.x, raw.y, raw.size, m ? "xy" : "none", mx, my);
    }
  }
#if defined(BOARD_TOUCH_RAW_MAP)
  if (!g_settings.touchCalValid) {      // measured default mapping (see board header)
    lgfx::touch_point_t raw;
    if (lcd.getTouchRaw(&raw, 1)) {
      int32_t w = lcd.width(), h = lcd.height();
      int32_t mx = (int32_t)(raw.y - TOUCH_RY_LEFT) * (w - 1) / (TOUCH_RY_RIGHT - TOUCH_RY_LEFT);
      int32_t my = (int32_t)(raw.x - TOUCH_RX_TOP) * (h - 1) / (TOUCH_RX_BOTTOM - TOUCH_RX_TOP);
      data->state = LV_INDEV_STATE_PRESSED;
      data->point.x = mx < 0 ? 0 : (mx >= w ? w - 1 : mx);
      data->point.y = my < 0 ? 0 : (my >= h ? h - 1 : my);
      if (s_touchLog) Serial.printf("TOUCH map %d %d\n", (int)data->point.x, (int)data->point.y);
    } else {
      data->state = LV_INDEV_STATE_RELEASED;
    }
    return;
  }
#endif
  if (lcd.getTouch(&x, &y)) {
    data->state = LV_INDEV_STATE_PRESSED;
    data->point.x = x;
    data->point.y = y;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

static uint32_t tick_cb() { return millis(); }

static void run_calibration() {
#if BOARD_TOUCH_CAL
  lcd.fillScreen(TFT_BLACK);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(textdatum_t::middle_center);
  lcd.setFont(&fonts::Font2);
  lcd.drawString("Touch calibration", lcd.width() / 2, lcd.height() / 2 - 12);
  lcd.drawString("tap the arrow in each corner", lcd.width() / 2, lcd.height() / 2 + 12);
  uint16_t cal[8];
  lcd.calibrateTouch(cal, TFT_CYAN, TFT_BLACK, (uint8_t)(lcd.width() / 16));
  memcpy(g_settings.touchCal, cal, sizeof(cal));
  g_settings.touchCalValid = true;
  settings_save();
  lcd.fillScreen(TFT_BLACK);
#endif
}

void display_calibrate_touch() {
  lcd.waitDMA();
  run_calibration();
  if (s_disp) lv_obj_invalidate(lv_screen_active());
}

void display_touch_log(bool on) { s_touchLog = on; }

void display_touch_info() {
  Serial.printf("TOUCHCAL valid %d:", (int)g_settings.touchCalValid);
  for (int i = 0; i < 8; ++i) Serial.printf(" %u", g_settings.touchCal[i]);
  Serial.printf("  screen %dx%d rot %d\n", (int)lcd.width(), (int)lcd.height(), (int)lcd.getRotation());
}

void display_set_brightness(uint8_t pct) {
  lcd.setBrightness((uint8_t)(pct * 255 / 100));
}

DisplayInfo display_init() {
  lcd.init();
  lcd.setRotation(BOARD_ROTATION);
  lcd.setColorDepth(16);
  lcd.fillScreen(TFT_BLACK);
  display_set_brightness(g_settings.brightness);

#if BOARD_TOUCH_CAL
  // Calibrate when the screen is held while powering up. On first boot (no
  // saved calibration) offer it, but never block the boot: a cluster must come
  // up even with nobody touching it. Without calibration the board's default
  // raw range is used; Settings -> Calibrate touch is always available.
  bool held = false;
  { uint16_t x, y; held = lcd.getTouchRaw(&x, &y); }
  if (held) {
    run_calibration();
  } else if (!g_settings.touchCalValid) {
    lcd.setTextColor(TFT_WHITE);
    lcd.setTextDatum(textdatum_t::middle_center);
    lcd.setFont(&fonts::Font2);
    lcd.drawString("Tap the screen to calibrate touch", lcd.width() / 2, lcd.height() / 2 - 10);
    lcd.drawString("(starting without it in 10 s)", lcd.width() / 2, lcd.height() / 2 + 12);
    Serial.println("Touch not calibrated: waiting 10 s for a tap");
    bool tapped = false;
    for (uint32_t t0 = millis(); millis() - t0 < 10000 && !tapped; delay(20)) {
      uint16_t x, y;
      tapped = lcd.getTouchRaw(&x, &y);
    }
    if (tapped) {
      while (true) { uint16_t x, y; if (!lcd.getTouchRaw(&x, &y)) break; delay(20); }  // wait for release
      run_calibration();
    } else {
      Serial.println("No tap: using default touch mapping");
    }
    lcd.fillScreen(TFT_BLACK);
  } else {
    lcd.setTouchCalibrate(g_settings.touchCal);
  }
#endif

  lv_init();
  lv_tick_set_cb(tick_cb);

  int32_t w = lcd.width(), h = lcd.height();
  s_disp = lv_display_create(w, h);
  lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
  size_t bytes = (size_t)w * BOARD_BUF_LINES * 2;
  void* b1 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  void* b2 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  // b2 may be NULL on low-memory builds: LVGL then works single-buffered.
  lv_display_set_buffers(s_disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(s_disp, flush_cb);

  lv_indev_t* touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touch_cb);

  DisplayInfo info;
  info.width = w;
  info.height = h;
  info.round = BOARD_ROUND;
  info.touchNeedsCal = BOARD_TOUCH_CAL;
  info.boardName = BOARD_NAME;
  return info;
}
#endif
