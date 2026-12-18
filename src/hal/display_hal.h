#pragma once
#include "lvgl.h"
#include <stdint.h>

struct DisplayInfo {
  int32_t width, height;
  bool round;
  bool touchNeedsCal;
  const char* boardName;
};

// Initialises panel, backlight, touch and LVGL (display + input device).
DisplayInfo display_init();
void display_set_brightness(uint8_t pct);
void display_calibrate_touch();
// Bench diagnostics (serial console): log every touch as raw + mapped
// coordinates, and print the stored calibration.
void display_touch_log(bool on);
void display_touch_info();
