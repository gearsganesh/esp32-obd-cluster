#include "ui.h"
#include "pages.h"
#include "../core/platform.h"
#include "../core/settings.h"
#include "../core/trip.h"
#include "../core/units.h"
#include "../obd/obd.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

static constexpr int kMaxPages = 12;
static Page* s_pages[kMaxPages];
static lv_obj_t* s_tiles[kMaxPages];
static int s_count = 0;
static int s_active = 0;

static lv_obj_t* s_tv;
static lv_obj_t *s_status, *s_stIcon, *s_stText, *s_stTitle, *s_stRight;
static lv_obj_t* s_dots[kMaxPages];
static lv_obj_t *s_alert, *s_alertLbl;
static uint32_t s_alertDismissUntil = 0, s_critSince = 0;
static uint32_t s_lastStatus = 0, s_lastFrame = 0, s_lastTrip = 0;

static const Ch kEngine[] = {Ch::COOLANT, Ch::OIL_TEMP, Ch::IAT, Ch::VOLTAGE, Ch::LOAD, Ch::TIMING};
static const Ch kAirFuel[] = {Ch::AFR, Ch::BOOST, Ch::MAF, Ch::THROTTLE, Ch::STFT, Ch::LTFT};

static uint32_t link_color(const ObdStatus& st) {
  if (st.state == LinkState::ONLINE) return OK;
  if (st.state == LinkState::NO_ECU) return WARN;
  if (st.state == LinkState::ERROR) return CRIT;
  return TEXT_FAINT;
}

static void set_active(int idx) {
  if (idx < 0 || idx >= s_count) return;
  s_active = idx;
  for (int i = 0; i < s_count; ++i) {
    bool on = i == idx;
    lv_obj_set_size(s_dots[i], on ? S(14) : S(5), S(5));
    lv_obj_set_style_bg_color(s_dots[i], c(on ? ACCENT : TEXT_FAINT), 0);
  }
  Page* p = s_pages[idx];
  lv_label_set_text(s_stTitle, p->title());
  bool hide = (L.round && p->ownsStatus()) || p->fullScreen();
  if (hide) lv_obj_add_flag(s_status, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(s_status, LV_OBJ_FLAG_HIDDEN);
  p->onShow();
}

static void tv_changed(lv_event_t* e) {
  lv_obj_t* tile = lv_tileview_get_tile_active(s_tv);
  for (int i = 0; i < s_count; ++i)
    if (s_tiles[i] == tile) set_active(i);
}

static void add_page(Page* p) {
  if (s_count >= kMaxPages) return;
  lv_obj_t* tile = lv_tileview_add_tile(s_tv, (uint8_t)s_count, 0, (lv_dir_t)(LV_DIR_LEFT | LV_DIR_RIGHT));
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
  s_tiles[s_count] = tile;
  s_pages[s_count++] = p;
  p->create(tile);
}

// ---- tap-to-navigate ------------------------------------------------------
// A plain tap (no scroll/swipe) on the left or right part of the screen goes to
// the previous / next page, unless it landed on a control with its own handler
// (buttons, switches, the alert banner ...). Swiping still works too.
static bool is_interactive(lv_obj_t* o) {
  for (; o; o = lv_obj_get_parent(o)) {
    for (int i = 0; i < s_count; ++i)
      if (o == s_tiles[i]) return false;          // reached the page itself
    if (o == s_tv) return false;
    if (lv_obj_get_event_count(o) > 0) return true;
  }
  return false;
}

static void tap_nav(lv_event_t* e) {
  lv_indev_t* indev = (lv_indev_t*)lv_event_get_current_target(e);
  lv_obj_t* hit = (lv_obj_t*)lv_event_get_param(e);
  if (hit && is_interactive(hit)) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  int32_t zone = L.w * 35 / 100;
  int target = s_active;
  if (p.x < zone) target = s_active - 1;
  else if (p.x >= L.w - zone) target = s_active + 1;
  if (target == s_active || target < 0 || target >= s_count) return;
  lv_tileview_set_tile_by_index(s_tv, (uint32_t)target, 0, LV_ANIM_ON);
  set_active(target);
}

static void build_status() {
  s_status = lv_obj_create(lv_screen_active());
  clear_frame(s_status);
  lv_obj_remove_flag(s_status, LV_OBJ_FLAG_CLICKABLE);
  if (!L.round) {
    lv_obj_set_size(s_status, L.w, L.statusH);
    lv_obj_set_pos(s_status, 0, 0);
    lv_obj_set_style_bg_color(s_status, c(BG), 0);
    lv_obj_set_style_bg_opa(s_status, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(s_status, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(s_status, c(LINE), 0);
    lv_obj_set_style_border_width(s_status, 1, 0);

    s_stIcon = label(s_status, text(12), TEXT_FAINT, LV_SYMBOL_BLUETOOTH);
    lv_obj_align(s_stIcon, LV_ALIGN_LEFT_MID, S(8), 0);
    s_stText = caption(s_status, "");
    lv_obj_align_to(s_stText, s_stIcon, LV_ALIGN_OUT_RIGHT_MID, S(5), 0);
    s_stTitle = caption(s_status, "");
    lv_obj_set_style_text_color(s_stTitle, c(TEXT), 0);
    lv_obj_align(s_stTitle, LV_ALIGN_CENTER, 0, 0);
    s_stRight = caption(s_status, "");
    lv_obj_align(s_stRight, LV_ALIGN_RIGHT_MID, -S(8), 0);
  } else {
    // Round: one centred line in the top band: [icon] TITLE
    lv_obj_set_size(s_status, L.w, S(20));
    lv_obj_set_pos(s_status, 0, L.cy - (int32_t)(L.r * 0.83f));
    lv_obj_set_flex_flow(s_status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_status, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_status, S(6), 0);
    s_stIcon = label(s_status, text(12), TEXT_FAINT, LV_SYMBOL_BLUETOOTH);
    s_stTitle = caption(s_status, "");
    lv_obj_set_style_text_color(s_stTitle, c(TEXT), 0);
    s_stText = nullptr;
    s_stRight = nullptr;
  }
}

static void build_dots() {
  lv_obj_t* row = lv_obj_create(lv_screen_active());
  clear_frame(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT, S(6));
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, S(5), 0);
  for (int i = 0; i < s_count; ++i) {
    lv_obj_t* d = lv_obj_create(row);
    clear_frame(d);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_size(d, S(5), S(5));
    s_dots[i] = d;
  }
  int32_t y = L.round ? L.cy + (int32_t)(L.r * 0.88f) : L.h - L.dotsH / 2;
  lv_obj_align(row, LV_ALIGN_TOP_MID, 0, y - S(3));
}

static void alert_clicked(lv_event_t*) {
  s_alertDismissUntil = plat_millis() + 120000;
  lv_obj_add_flag(s_alert, LV_OBJ_FLAG_HIDDEN);
}

static void build_alert() {
  s_alert = lv_obj_create(lv_layer_top());
  clear_frame(s_alert);
  lv_obj_set_style_bg_color(s_alert, c(CRIT), 0);
  lv_obj_set_style_bg_opa(s_alert, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(s_alert, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(s_alert, S(14), 0);
  lv_obj_set_style_pad_ver(s_alert, S(5), 0);
  lv_obj_set_style_shadow_color(s_alert, c(CRIT), 0);
  lv_obj_set_style_shadow_width(s_alert, S(18), 0);
  lv_obj_set_style_shadow_opa(s_alert, LV_OPA_40, 0);
  lv_obj_set_size(s_alert, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  s_alertLbl = label(s_alert, text(14), 0xFFFFFF, "");
  lv_obj_set_style_text_letter_space(s_alertLbl, S(1), 0);
  int32_t y = L.round ? -(int32_t)(L.r * 0.30f) : -(L.dotsH + S(4));
  lv_obj_align(s_alert, LV_ALIGN_BOTTOM_MID, 0, y);
  lv_obj_add_flag(s_alert, (lv_obj_flag_t)(LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_add_event_cb(s_alert, alert_clicked, LV_EVENT_CLICKED, nullptr);
}

// ---------------------------------------------------------------------------
void ui_init(int32_t w, int32_t h, bool round, const UiHooks& hooks) {
  layout_init(w, h, round);
  styles_init();

  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, c(BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  s_tv = lv_tileview_create(scr);
  lv_obj_set_size(s_tv, w, h);
  lv_obj_set_style_bg_opa(s_tv, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollbar_mode(s_tv, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(s_tv, tv_changed, LV_EVENT_VALUE_CHANGED, nullptr);

  add_page(page_race_create());
  add_page(page_drive_create());
  add_page(page_gauges_create("ENGINE", kEngine, 6));
  add_page(page_gauges_create("AIR / FUEL", kAirFuel, 6));
  add_page(page_trend_create());
  add_page(page_perf_create());
  add_page(page_trip_create());
  add_page(page_diag_create());
  add_page(page_settings_create(hooks));

  for (lv_indev_t* in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in))
    if (lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER)
      lv_indev_add_event_cb(in, tap_nav, LV_EVENT_SHORT_CLICKED, nullptr);

  build_status();
  build_dots();
  build_alert();
  set_active(0);
}

int ui_page_count() { return s_count; }

void ui_show_page(int idx) {
  if (idx < 0 || idx >= s_count) return;
  lv_tileview_set_tile_by_index(s_tv, (uint32_t)idx, 0, LV_ANIM_OFF);
  set_active(idx);
}

static void update_status(const ObdStatus& st) {
  lv_obj_set_style_text_color(s_stIcon, c(link_color(st)), 0);
  if (s_stText) {
    const char* txt = obd_state_text(st.state);
    lv_label_set_text(s_stText, txt);
  }
  if (s_stRight) {
    char buf[24];
    float v;
    if (ch_get(Ch::VOLTAGE, &v)) snprintf(buf, sizeof(buf), LV_SYMBOL_CHARGE " %.1fV", v);
    else snprintf(buf, sizeof(buf), LV_SYMBOL_CHARGE " --");
    lv_label_set_text(s_stRight, buf);
  }
}

static void update_alert(uint32_t now) {
  struct Watch { Ch ch; const char* msg; };
  static const Watch kWatch[] = {
    {Ch::COOLANT, "ENGINE HOT"}, {Ch::OIL_TEMP, "OIL HOT"},
    {Ch::VOLTAGE, "CHARGING"}, {Ch::FUEL_LEVEL, "LOW FUEL"},
  };
  const Watch* hit = nullptr;
  float hv = 0;
  bool running = ch_value(Ch::RPM) > 500;
  for (const Watch& w : kWatch) {
    float v;
    if (!ch_get(w.ch, &v)) continue;
    if (w.ch == Ch::VOLTAGE && !running) continue;
    if (ch_level(w.ch, v) == Level::CRIT) { hit = &w; hv = v; break; }
  }
  if (!hit) { s_critSince = 0; lv_obj_add_flag(s_alert, LV_OBJ_FLAG_HIDDEN); return; }
  if (!s_critSince) s_critSince = now;
  if (now - s_critSince < 1500 || now < s_alertDismissUntil) return;
  char val[12], buf[48];
  DisplayValue d = units_convert(hit->ch, hv);
  units_format_value(d.v, d.decimals, val, sizeof(val));
  snprintf(buf, sizeof(buf), LV_SYMBOL_WARNING "  %s  %s%s", hit->msg, val, d.unit);
  lv_label_set_text(s_alertLbl, buf);
  lv_obj_remove_flag(s_alert, LV_OBJ_FLAG_HIDDEN);
  // gentle pulse
  lv_obj_set_style_bg_opa(s_alert, (now / 500) % 2 ? LV_OPA_COVER : LV_OPA_80, 0);
}

void ui_update() {
  uint32_t now = plat_millis();
  if (now - s_lastTrip >= 100) {
    s_lastTrip = now;
    trip_update(now);
    for (int i = 0; i < s_count; ++i) s_pages[i]->background(now);
  }
  if (now - s_lastFrame >= 30) {
    s_lastFrame = now;
    s_pages[s_active]->update(now);
  }
  if (now - s_lastStatus >= 250) {
    s_lastStatus = now;
    ObdStatus st;
    obd_get_status(&st);
    update_status(st);
    update_alert(now);
  }
}
