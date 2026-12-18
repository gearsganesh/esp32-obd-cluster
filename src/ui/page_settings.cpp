// Settings: units, fuel, shift light, brightness, demo mode, adapter.
#include "pages.h"
#include "../core/settings.h"
#include "../core/trip.h"
#include "../obd/obd.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

using namespace theme;

#ifndef FW_VERSION
#define FW_VERSION "1.0.0"
#endif

static UiHooks s_hooks;

class SettingsPage : public Page {
public:
  const char* title() const override { return "SETTINGS"; }

  void create(lv_obj_t* tile) override {
    int32_t m = L.round ? 0 : S(6);
    list_ = lv_obj_create(tile);
    clear_frame(list_);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_bg_color(list_, c(TEXT_FAINT), LV_PART_SCROLLBAR);
    lv_obj_set_style_width(list_, S(2), LV_PART_SCROLLBAR);
    lv_obj_set_pos(list_, L.safeX + m, L.safeY + m);
    lv_obj_set_size(list_, L.safeW - 2 * m, L.safeH - 2 * m);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list_, S(5), 0);
    lv_obj_set_style_pad_bottom(list_, L.round ? S(40) : S(6), 0);

    segmented(row("UNITS"), "METRIC\nIMPERIAL", (int)g_settings.units, [](int i) {
      g_settings.units = (UnitSystem)i;
    });
    segmented(row("FUEL"), "PETROL\nDIESEL\nE85\nLPG", (int)g_settings.fuel, [](int i) {
      g_settings.fuel = (FuelType)i;
    });
    toggle(row("BOOST IN PSI"), g_settings.pressureInPsi, [](bool v) { g_settings.pressureInPsi = v; });
    stepper(row("SHIFT LIGHT"), &shiftVal_, [](int d) {
      g_settings.shiftRpm = (uint16_t)iclamp(g_settings.shiftRpm + d * 100, 2000, 12000);
    });
    stepper(row("REDLINE"), &redVal_, [](int d) {
      g_settings.redlineRpm = (uint16_t)iclamp(g_settings.redlineRpm + d * 100, 3000, 12000);
    });
    stepper(row("RPM SCALE"), &scaleVal_, [](int d) {
      g_settings.rpmScaleMax = (uint16_t)iclamp(g_settings.rpmScaleMax + d * 1000, 4000, 12000);
    });
    stepper(row("ENGINE SIZE (NO MAF)"), &dispVal_, [](int d) {
      float v = g_settings.displacementL + d * 0.1f;
      g_settings.displacementL = v < 0.6f ? 0.6f : (v > 8.0f ? 8.0f : v);
    });

    lv_obj_t* br = row("BRIGHTNESS");
    lv_obj_t* sl = lv_slider_create(br);
    lv_obj_set_size(sl, (L.safeW - 2 * m) / 2, S(6));
    lv_slider_set_range(sl, 5, 100);
    lv_slider_set_value(sl, g_settings.brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, c(LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, c(ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, c(TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(sl, S(5), LV_PART_KNOB);
    lv_obj_set_ext_click_area(sl, S(12));
    lv_obj_add_event_cb(sl, [](lv_event_t* e) {
      lv_obj_t* s = (lv_obj_t*)lv_event_get_target(e);
      g_settings.brightness = (uint8_t)lv_slider_get_value(s);
      if (s_hooks.setBrightness) s_hooks.setBrightness(g_settings.brightness);
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(sl, [](lv_event_t*) { settings_save(); }, LV_EVENT_RELEASED, nullptr);

    toggle(row("DEMO MODE"), g_settings.demoMode, [](bool v) {
      g_settings.demoMode = v;
      obd_set_demo(v);
    });
    toggle(row("FAST POLLING"), g_settings.fastPoll, [](bool v) { g_settings.fastPoll = v; });

    lv_obj_t* actions = lv_obj_create(list_);
    clear_frame(actions);
    lv_obj_set_size(actions, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(actions, S(6), 0);
    lv_obj_set_style_pad_row(actions, S(6), 0);
    lv_obj_set_style_pad_top(actions, S(4), 0);
    lv_obj_t* b = button(actions, "FORGET ADAPTER", WARN);
    lv_obj_add_event_cb(b, [](lv_event_t*) { obd_request_forget_adapter(); }, LV_EVENT_CLICKED, nullptr);
    b = button(actions, "RESET PEAKS", TEXT_DIM);
    lv_obj_add_event_cb(b, [](lv_event_t*) { peaks_reset(); }, LV_EVENT_CLICKED, nullptr);
    if (s_hooks.calibrateTouch) {
      b = button(actions, "CALIBRATE TOUCH", TEXT_DIM);
      lv_obj_add_event_cb(b, [](lv_event_t*) { s_hooks.calibrateTouch(); }, LV_EVENT_CLICKED, nullptr);
    }

    char about[96];
    snprintf(about, sizeof(about), "OBD Cluster " FW_VERSION "   |   %s   |   %dx%d", s_hooks.boardName, (int)L.w, (int)L.h);
    lv_obj_t* a = label(list_, text(11), TEXT_FAINT, about);
    lv_obj_set_width(a, lv_pct(100));
    lv_obj_set_style_text_align(a, LV_TEXT_ALIGN_CENTER, 0);
    refresh();
  }

  void update(uint32_t) override {}
  void onShow() override { refresh(); }

private:
  using IntFn = void (*)(int);
  using BoolFn = void (*)(bool);

  void refresh() {
    char b[16];
    lv_label_set_text_fmt(shiftVal_, "%d", g_settings.shiftRpm);
    lv_label_set_text_fmt(redVal_, "%d", g_settings.redlineRpm);
    lv_label_set_text_fmt(scaleVal_, "%d", g_settings.rpmScaleMax);
    snprintf(b, sizeof(b), "%.1f L", g_settings.displacementL);
    lv_label_set_text(dispVal_, b);
  }

  lv_obj_t* row(const char* name) {
    lv_obj_t* r = panel(list_);
    lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_min_height(r, S(34), 0);
    lv_obj_set_style_pad_ver(r, S(5), 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* l = caption(r, name);
    lv_obj_set_style_text_color(l, c(TEXT), 0);
    return r;
  }

  static void segmented(lv_obj_t* parent, const char* opts, int sel, IntFn fn) {
    // Build a row of checkable buttons; first one checked = sel.
    lv_obj_t* box = lv_obj_create(parent);
    clear_frame(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(box, S(3), 0);
    char buf[48];
    snprintf(buf, sizeof(buf), "%s", opts);
    int idx = 0;
    for (char* tok = buf; tok && *tok; ++idx) {
      char* nl = strchr(tok, '\n');
      if (nl) *nl = 0;
      lv_obj_t* b = lv_button_create(box);
      lv_obj_remove_style_all(b);
      lv_obj_set_style_radius(b, S(6), 0);
      lv_obj_set_style_pad_hor(b, S(7), 0);
      lv_obj_set_style_pad_ver(b, S(4), 0);
      lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(b, c(SURFACE2), 0);
      lv_obj_set_style_bg_color(b, c(ACCENT), LV_STATE_CHECKED);
      lv_obj_set_style_text_color(b, c(TEXT_DIM), 0);
      lv_obj_set_style_text_color(b, c(BG), LV_STATE_CHECKED);
      lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
      if (idx == sel) lv_obj_add_state(b, LV_STATE_CHECKED);
      lv_obj_t* l = lv_label_create(b);
      lv_obj_set_style_text_font(l, text(11), 0);
      lv_label_set_text(l, tok);
      lv_obj_set_user_data(b, (void*)(intptr_t)idx);
      lv_obj_add_event_cb(b, [](lv_event_t* e) {
        lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
        lv_obj_t* parentBox = lv_obj_get_parent(btn);
        for (uint32_t i = 0; i < lv_obj_get_child_count(parentBox); ++i)
          lv_obj_remove_state(lv_obj_get_child(parentBox, i), LV_STATE_CHECKED);
        lv_obj_add_state(btn, LV_STATE_CHECKED);
        ((IntFn)lv_event_get_user_data(e))((int)(intptr_t)lv_obj_get_user_data(btn));
        settings_save();
      }, LV_EVENT_CLICKED, (void*)fn);
      tok = nl ? nl + 1 : nullptr;
    }
  }

  static void toggle(lv_obj_t* parent, bool on, BoolFn fn) {
    lv_obj_t* sw = lv_switch_create(parent);
    lv_obj_set_size(sw, S(38), S(20));
    lv_obj_set_style_bg_color(sw, c(LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, c(ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, c(TEXT), LV_PART_KNOB);
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, [](lv_event_t* e) {
      lv_obj_t* s = (lv_obj_t*)lv_event_get_target(e);
      ((BoolFn)lv_event_get_user_data(e))(lv_obj_has_state(s, LV_STATE_CHECKED));
      settings_save();
    }, LV_EVENT_VALUE_CHANGED, (void*)fn);
  }

  void stepper(lv_obj_t* parent, lv_obj_t** valOut, IntFn fn) {
    lv_obj_t* box = lv_obj_create(parent);
    clear_frame(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, S(6), 0);
    for (int dir = -1; dir <= 1; dir += 2) {
      lv_obj_t* b = button(box, dir < 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS, ACCENT);
      lv_obj_set_style_pad_hor(b, S(9), 0);
      lv_obj_set_style_pad_ver(b, S(4), 0);
      lv_obj_set_user_data(b, (void*)(intptr_t)dir);
      lv_obj_add_event_cb(b, [](lv_event_t* e) {
        lv_obj_t* btn = (lv_obj_t*)lv_event_get_current_target(e);
        ((IntFn)lv_event_get_user_data(e))((int)(intptr_t)lv_obj_get_user_data(btn));
        settings_save();
        s_self->refresh();
      }, LV_EVENT_CLICKED, (void*)fn);
      if (dir < 0) {
        *valOut = label(box, text(17), TEXT, "");
        lv_obj_set_width(*valOut, S(48));
        lv_obj_set_style_text_align(*valOut, LV_TEXT_ALIGN_CENTER, 0);
      }
    }
  }

public:
  static SettingsPage* s_self;

private:
  lv_obj_t* list_ = nullptr;
  lv_obj_t *shiftVal_ = nullptr, *redVal_ = nullptr, *scaleVal_ = nullptr, *dispVal_ = nullptr;
};

SettingsPage* SettingsPage::s_self = nullptr;

Page* page_settings_create(const UiHooks& hooks) {
  s_hooks = hooks;
  SettingsPage* p = new SettingsPage();
  SettingsPage::s_self = p;
  return p;
}
