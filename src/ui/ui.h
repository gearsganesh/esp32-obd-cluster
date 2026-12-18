// Cluster UI entry points. The display HAL creates the LVGL display and input
// device, then calls ui_init() once and ui_update() from the LVGL thread.
#pragma once
#include "lvgl.h"
#include <stdint.h>

struct UiHooks {
  void (*setBrightness)(uint8_t pct) = nullptr;
  void (*calibrateTouch)() = nullptr;   // nullptr hides the menu entry
  const char* boardName = "";
};

void ui_init(int32_t w, int32_t h, bool round, const UiHooks& hooks);
void ui_update();                 // call every ~20-40 ms
void ui_show_page(int index);     // for the simulator / screenshots
int  ui_page_count();
