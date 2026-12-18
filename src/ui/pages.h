// Internal page interface.
#pragma once
#include "lvgl.h"
#include "theme.h"
#include "ui.h"
#include "../core/channels.h"

class Page {
public:
  virtual ~Page() {}
  virtual const char* title() const = 0;
  virtual void create(lv_obj_t* tile) = 0;
  // Called every frame while the page is visible.
  virtual void update(uint32_t nowMs) = 0;
  virtual void onShow() {}
  // Called ~10x per second for every page, visible or not (history, timers).
  virtual void background(uint32_t nowMs) {}
  // Round panels: page draws its own status line instead of the global one.
  virtual bool ownsStatus() const { return false; }
  // Page fills the whole screen (global status bar hidden) on any panel shape.
  virtual bool fullScreen() const { return false; }
};

Page* page_race_create();
Page* page_drive_create();
Page* page_gauges_create(const char* title, const Ch* channels, int count);
Page* page_trend_create();
Page* page_perf_create();
Page* page_trip_create();
Page* page_diag_create();
Page* page_settings_create(const UiHooks& hooks);

// Shared helper: a metric tile (label, value, unit, range bar).
struct MetricTile {
  lv_obj_t* root = nullptr;
  lv_obj_t* lbl = nullptr;
  lv_obj_t* val = nullptr;
  lv_obj_t* unit = nullptr;
  lv_obj_t* bar = nullptr;
  Ch ch = Ch::COOLANT;
  char last[16] = "";
  uint32_t lastColor = 0;
  uint32_t lastBarColor = 0;
  const char* lastUnit = nullptr;
  bool card = true;
  bool right = false;
  const char* shortLabel = nullptr;

  // card=false draws a bare metric (drive page): caption carries the unit,
  // optionally right-aligned for the right-hand column.
  void create(lv_obj_t* parent, Ch c, int32_t w, int32_t h, bool card = true,
              const char* shortLabel = nullptr, bool alignRight = false);
  void update();
  void placeUnit();
};

// Simple value cell used by the trip / performance pages.
struct StatCell {
  lv_obj_t* root = nullptr;
  lv_obj_t* val = nullptr;
  lv_obj_t* unit = nullptr;
  char last[16] = "";
  const char* lastUnit = nullptr;
  void create(lv_obj_t* parent, const char* caption, int32_t w, int32_t h);
  void set(const char* value, const char* unitTxt, uint32_t color = theme::TEXT);
};

// Lays out n cells in a grid filling the safe area (3x2 landscape, 2x3 otherwise).
// `reserveBottom` keeps space free below the grid (for buttons).
void grid_layout(int n, int32_t reserveTop, int32_t reserveBottom, int32_t* x, int32_t* y, int32_t* w, int32_t* h);

// Formats "1:23:45" / "12:05" style durations.
void fmt_duration(uint32_t ms, char* buf, size_t len);
