// LVGL configuration shared by the ESP32 firmware and the PC simulator.
// Only options that differ from LVGL's defaults are listed here.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

#ifdef CLUSTER_SIMULATOR
  #define LV_MEM_SIZE (1024U * 1024U)
  #ifndef CLUSTER_HEADLESS          // headless build: screenshots only, no SDL
  #define LV_USE_SDL 1
  #endif
  #define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT
  #define LV_SDL_BUF_COUNT 1
  #define LV_SDL_ACCELERATED 0
  #define LV_USE_LOG 1
  #define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
  #define LV_LOG_PRINTF 1
#else
  // ESP32: let LVGL allocate widgets from the normal heap instead of a fixed
  // pool (the full UI needs ~70 KB on a 32-bit target). Draw buffers are
  // allocated separately in DMA capable RAM by the display HAL.
  #define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
  #define LV_USE_LOG 0
#endif

#define LV_DEF_REFR_PERIOD 20
#define LV_DPI_DEF 130

// Rendering
#define LV_DRAW_SW_COMPLEX 1
#define LV_USE_DRAW_SW_ASM LV_DRAW_SW_ASM_NONE

// Fonts: the UI ships its own (src/ui/fonts); keep one built-in as default.
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#define LV_USE_FONT_COMPRESSED 0

// Unused widgets / features off to save flash
#define LV_USE_CALENDAR 0
#define LV_USE_KEYBOARD 0
#define LV_USE_TABLE 0
#define LV_USE_TEXTAREA 0
#define LV_USE_SPINBOX 0
#define LV_USE_ROLLER 0
#define LV_USE_DROPDOWN 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_ANIMIMG 0
#define LV_USE_SPAN 0
#define LV_USE_WIN 0
#define LV_USE_TABVIEW 0
#define LV_USE_LIST 0
#define LV_USE_LED 0
#define LV_USE_CHECKBOX 0
#define LV_USE_CANVAS 0
#define LV_USE_IME_PINYIN 0
#define LV_USE_FILE_EXPLORER 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 0

#endif
