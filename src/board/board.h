// Board selection. Each board header defines an `LGFX` class (LovyanGFX
// display + touch + backlight) and these macros:
//
//   BOARD_NAME        human readable name (shown in Settings)
//   BOARD_ROTATION    LovyanGFX rotation giving the intended orientation
//   BOARD_ROUND       1 for circular panels (UI switches to the round layout)
//   BOARD_TOUCH_CAL   1 if the touch needs calibration (resistive XPT2046)
//   BOARD_BUF_LINES   height of each LVGL draw buffer in lines (2 buffers, DMA RAM)
//
// Pick one with -D BOARD_xxx in platformio.ini. Adding a display = adding a header.
#pragma once

#if defined(BOARD_CYD28)
  #include "board_cyd28.h"
#elif defined(BOARD_ILI9341_28)
  #include "board_ili9341_28.h"
#elif defined(BOARD_ILI9341_28_SPLIT)
  #include "board_ili9341_28_split.h"
#elif defined(BOARD_ST7796_35)
  #include "board_st7796_35.h"
#else
  #error "No board selected: add -D BOARD_CYD28 (or another BOARD_xxx) to build_flags"
#endif

#ifndef BOARD_BUF_LINES
#define BOARD_BUF_LINES 40
#endif
