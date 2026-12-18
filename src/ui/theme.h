// Visual language + resolution-independent layout.
//
// Every size in the UI is written for a 240 px reference screen and passed
// through S(). The Layout decides the scale from the real resolution and
// whether the panel is round, so the same pages render on 2.8" 320x240,
// 3.5" 480x320, 1.75" 466x466 round, 7" 800x480 ... without per-screen code.
#pragma once
#include "lvgl.h"
#include <stdint.h>
#include <math.h>
#include "../core/channels.h"

namespace theme {

// ---- palette -------------------------------------------------------------
// Gearsmotortune head-unit app, dark mode (Theme.kt / UiKit.kt), accent "Ice".
constexpr uint32_t BG        = 0x000000;   // bgBottom
constexpr uint32_t SURFACE   = 0x0E1116;   // panel
constexpr uint32_t SURFACE2  = 0x161A20;
constexpr uint32_t LINE      = 0x2A2E34;   // ink(45) edge
constexpr uint32_t TEXT      = 0xF2F4F7;
constexpr uint32_t TEXT_DIM  = 0x8A94A3;
constexpr uint32_t TEXT_FAINT= 0x4B5563;
constexpr uint32_t ACCENT    = 0x62D2FF;   // Ice
constexpr uint32_t ACCENT_2  = 0xA884FF;   // Violet (secondary series)
constexpr uint32_t OK        = 0x3BE3A5;   // Emerald
constexpr uint32_t WARN      = 0xFFB547;   // Amber
constexpr uint32_t CRIT      = 0xFF3B42;   // Red
constexpr uint32_t SHIFT     = 0xFF2D3A;
constexpr uint32_t COLD      = 0x3D8BFF;

inline lv_color_t c(uint32_t hex) { return lv_color_hex(hex); }
uint32_t level_color(Level l);

// ---- sporty channel colours (Gearsmotortune accent palette) ----------------
constexpr uint32_t C_ICE = 0x62D2FF, C_EMERALD = 0x3BE3A5, C_AMBER = 0xFFB547, C_RED = 0xFF3B42,
                   C_VIOLET = 0xA884FF, C_TEAL = 0x22D3C5, C_LIME = 0xB6FF3B, C_ORANGE = 0xFF7A1A,
                   C_MAGENTA = 0xFF3DCB, C_GOLD = 0xFFC93C, C_BLUE = 0x3D8BFF, C_PEARL = 0xE9ECF1;
uint32_t ch_color(Ch c);                    // identity colour of a channel
uint32_t ch_value_color(Ch c, float v);     // state colour (water/battery/intake), else identity
uint32_t rpm_color(float rpm, float shiftRpm, float redlineRpm);  // ice->green->amber->red
uint32_t mix(uint32_t a, uint32_t b, float t);

// ---- layout --------------------------------------------------------------
struct Layout {
  int32_t w = 320, h = 240;
  bool round = false;
  float s = 1.0f;              // scale vs 240 px reference
  int32_t cx = 160, cy = 120;  // screen centre
  int32_t r = 120;             // radius (round panels)
  // Area that is safe to put rectangular content in (inside the circle on round panels)
  int32_t safeX = 0, safeY = 0, safeW = 320, safeH = 240;
  int32_t statusH = 22;        // status bar height (rect) / band (round)
  int32_t dotsH = 14;          // page indicator band
};

extern Layout L;

void layout_init(int32_t w, int32_t h, bool round);
inline int32_t S(float px) { return (int32_t)lroundf(px * L.s); }
inline int32_t imax(int32_t a, int32_t b) { return a > b ? a : b; }
inline int32_t iclamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- fonts -----------------------------------------------------------------
// Text fonts contain ASCII + degree sign + LV_SYMBOL_* icons.
// Number fonts contain only digits and . , : - + % / and space.
const lv_font_t* text(float refPx);         // size given at 240 px reference
const lv_font_t* num(float refPx);
const lv_font_t* text_px(int32_t px);       // absolute pixel size
const lv_font_t* num_px(int32_t px);

// ---- shared styles ---------------------------------------------------------
void styles_init();
lv_obj_t* panel(lv_obj_t* parent);         // rounded surface card
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* f, uint32_t color, const char* txt = "");
lv_obj_t* caption(lv_obj_t* parent, const char* txt);  // small spaced uppercase label
lv_obj_t* button(lv_obj_t* parent, const char* txt, uint32_t color = ACCENT);
void clear_frame(lv_obj_t* o);             // transparent, no border, no padding, no scroll

}  // namespace theme
