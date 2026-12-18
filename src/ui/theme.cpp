#include "theme.h"
#include <stdlib.h>

#define FONT_LIST(X) \
  X(text, 11) X(text, 13) X(text, 15) X(text, 17) X(text, 20) X(text, 24) X(text, 28) X(text, 32)
#define NUM_LIST(X) \
  X(num, 28) X(num, 36) X(num, 44) X(num, 52) X(num, 64) X(num, 80) X(num, 100) X(num, 124) X(num, 144)

#define DECL(kind, sz) LV_FONT_DECLARE(font_##kind##_##sz)
FONT_LIST(DECL)
NUM_LIST(DECL)

namespace theme {

Layout L;

struct FontEntry { int32_t px; const lv_font_t* f; };
#define ENTRY(kind, sz) {sz, &font_##kind##_##sz},
static const FontEntry kText[] = {FONT_LIST(ENTRY)};
static const FontEntry kNum[] = {NUM_LIST(ENTRY)};

template <size_t N>
static const lv_font_t* pick(const FontEntry (&list)[N], int32_t px) {
  const FontEntry* best = &list[0];
  for (const FontEntry& e : list)
    if (abs(e.px - px) < abs(best->px - px)) best = &e;
  return best->f;
}

const lv_font_t* text_px(int32_t px) { return pick(kText, px); }
const lv_font_t* num_px(int32_t px) {
  // Below the smallest digits font fall back to the text family (same typeface).
  if (px < 26) return text_px(px);
  return pick(kNum, px);
}
const lv_font_t* text(float ref) { return text_px(S(ref)); }
const lv_font_t* num(float ref) { return num_px(S(ref)); }

uint32_t level_color(Level l) {
  switch (l) {
    case Level::WARN: return WARN;
    case Level::CRIT: return CRIT;
    default:          return TEXT;
  }
}

uint32_t mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  uint32_t r = 0;
  for (int sh = 0; sh <= 16; sh += 8) {
    float x = ((a >> sh) & 0xFF) + ((((b >> sh) & 0xFF)) - (float)((a >> sh) & 0xFF)) * t;
    r |= (uint32_t)(x + 0.5f) << sh;
  }
  return r;
}

uint32_t ch_color(Ch c) {
  switch (c) {
    case Ch::RPM: case Ch::SPEED:          return C_ICE;
    case Ch::COOLANT:                      return C_EMERALD;
    case Ch::VOLTAGE:                      return C_GOLD;
    case Ch::THROTTLE:                     return C_LIME;
    case Ch::LOAD: case Ch::OIL_TEMP:      return C_ORANGE;
    case Ch::IAT: case Ch::AMBIENT:        return C_TEAL;
    case Ch::MAP: case Ch::BOOST: case Ch::BARO: return C_VIOLET;
    case Ch::TIMING:                       return C_MAGENTA;
    case Ch::MAF:                          return C_BLUE;
    case Ch::AFR: case Ch::LAMBDA:         return C_GOLD;
    case Ch::STFT: case Ch::LTFT:          return C_PEARL;
    case Ch::FUEL_LEVEL: case Ch::FUEL_RATE: case Ch::ECONOMY: return C_EMERALD;
    default:                               return ACCENT;
  }
}

uint32_t ch_value_color(Ch c, float v) {
  switch (c) {
    case Ch::COOLANT:                       // cold blue -> normal green -> hot amber -> red
      if (v < 60) return C_BLUE;
      if (v < 75) return mix(C_BLUE, C_EMERALD, (v - 60) / 15);
      if (v < 100) return C_EMERALD;
      if (v < 105) return C_AMBER;
      return C_RED;
    case Ch::VOLTAGE:
      if (v < 11.8f) return C_RED;
      if (v < 12.4f) return C_AMBER;
      if (v <= 14.8f) return C_EMERALD;
      if (v <= 15.2f) return C_AMBER;
      return C_RED;
    case Ch::IAT:
      if (v < 45) return C_TEAL;
      if (v < 60) return C_AMBER;
      return C_RED;
    default:
      return ch_color(c);
  }
}

uint32_t rpm_color(float rpm, float shift, float redline) {
  float g = shift * 0.55f;
  if (rpm < g) return mix(C_ICE, C_EMERALD, rpm / g);
  if (rpm < shift) return mix(C_EMERALD, C_AMBER, (rpm - g) / (shift - g));
  if (rpm < redline) return mix(C_AMBER, C_RED, (rpm - shift) / (redline - shift));
  return C_RED;
}

void layout_init(int32_t w, int32_t h, bool round) {
  L.w = w; L.h = h; L.round = round;
  L.cx = w / 2; L.cy = h / 2;
  int32_t m = w < h ? w : h;
  L.r = m / 2;
  // A round panel loses its corners, so it gets a slightly smaller scale.
  L.s = round ? m / 280.0f : m / 240.0f;
  if (!round && (float)w / h > 1.9f) L.s = h / 240.0f;   // very wide bar displays
  L.statusH = S(22);
  L.dotsH = S(14);
  if (round) {
    // Rectangle inside the circle, leaving bands for the status text and page dots.
    int32_t half = (int32_t)(L.r * 0.70f);
    L.safeX = L.cx - half; L.safeW = 2 * half;
    L.safeY = L.cy - half; L.safeH = 2 * half;
  } else {
    L.safeX = 0; L.safeW = w;
    L.safeY = L.statusH; L.safeH = h - L.statusH - L.dotsH;
  }
}

// ---------------------------------------------------------------------------
static lv_style_t s_panel, s_btn, s_btn_pr;
static bool s_inited = false;

void styles_init() {
  if (s_inited) return;
  s_inited = true;
  lv_style_init(&s_panel);
  lv_style_set_bg_color(&s_panel, c(SURFACE));
  lv_style_set_bg_opa(&s_panel, LV_OPA_COVER);
  lv_style_set_border_color(&s_panel, c(LINE));
  lv_style_set_border_width(&s_panel, 1);
  lv_style_set_radius(&s_panel, S(9));
  lv_style_set_pad_all(&s_panel, S(7));
  lv_style_set_shadow_width(&s_panel, 0);

  lv_style_init(&s_btn);
  lv_style_set_bg_color(&s_btn, c(SURFACE2));
  lv_style_set_bg_opa(&s_btn, LV_OPA_COVER);
  lv_style_set_border_width(&s_btn, 1);
  lv_style_set_radius(&s_btn, S(8));
  lv_style_set_pad_hor(&s_btn, S(12));
  lv_style_set_pad_ver(&s_btn, S(7));
  lv_style_set_shadow_width(&s_btn, 0);

  lv_style_init(&s_btn_pr);
  lv_style_set_bg_color(&s_btn_pr, c(LINE));
  lv_style_set_transform_width(&s_btn_pr, -1);
  lv_style_set_transform_height(&s_btn_pr, -1);
}

void clear_frame(lv_obj_t* o) {
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t* panel(lv_obj_t* parent) {
  lv_obj_t* p = lv_obj_create(parent);
  lv_obj_remove_style_all(p);
  lv_obj_add_style(p, &s_panel, 0);
  lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  return p;
}

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* f, uint32_t color, const char* txt) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c(color), 0);
  lv_label_set_text(l, txt);
  return l;
}

lv_obj_t* caption(lv_obj_t* parent, const char* txt) {
  lv_obj_t* l = label(parent, text(10.5f), TEXT_DIM, txt);
  lv_obj_set_style_text_letter_space(l, S(1), 0);
  return l;
}

lv_obj_t* button(lv_obj_t* parent, const char* txt, uint32_t color) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, &s_btn, 0);
  lv_obj_add_style(b, &s_btn_pr, LV_STATE_PRESSED);
  lv_obj_set_style_border_color(b, c(color), 0);
  lv_obj_set_style_border_opa(b, LV_OPA_60, 0);
  lv_obj_t* l = label(b, text(13), color, txt);
  lv_obj_set_style_text_letter_space(l, S(1), 0);
  lv_obj_center(l);
  return b;
}

}  // namespace theme
