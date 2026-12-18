// 30 second rolling chart of speed and RPM.
#include "pages.h"
#include "../core/settings.h"
#include "../core/units.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

class TrendPage : public Page {
public:
  const char* title() const override { return "TREND"; }

  void create(lv_obj_t* tile) override {
    int32_t m = L.round ? 0 : S(8);
    int32_t x = L.safeX + m, y = L.safeY + S(4), w = L.safeW - 2 * m, h = L.safeH - S(4) - m;
    int32_t legendH = S(26);

    lv_obj_t* legend = lv_obj_create(tile);
    clear_frame(legend);
    lv_obj_set_pos(legend, x, y);
    lv_obj_set_size(legend, w, legendH);
    lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(legend, S(6), 0);
    speedVal_ = legendItem(legend, ACCENT, "SPEED");
    lv_obj_t* spacer = lv_obj_create(legend);
    clear_frame(spacer);
    lv_obj_set_size(spacer, S(8), 1);
    rpmVal_ = legendItem(legend, ACCENT_2, "RPM");

    lv_obj_t* card = panel(tile);
    lv_obj_set_pos(card, x, y + legendH);
    lv_obj_set_size(card, w, h - legendH);
    lv_obj_set_style_pad_all(card, S(6), 0);

    chart_ = lv_chart_create(card);
    lv_obj_set_size(chart_, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(chart_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart_, 0, 0);
    lv_obj_set_style_pad_all(chart_, 0, 0);
    lv_obj_set_style_line_color(chart_, c(LINE), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart_, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart_, S(2), LV_PART_ITEMS);
    lv_obj_set_style_width(chart_, 0, LV_PART_INDICATOR);   // no point markers
    lv_obj_set_style_height(chart_, 0, LV_PART_INDICATOR);
    lv_chart_set_type(chart_, LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(chart_, 4, 0);
    lv_chart_set_point_count(chart_, kPoints);
    lv_chart_set_update_mode(chart_, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_axis_range(chart_, LV_CHART_AXIS_PRIMARY_Y, 0, 200);
    lv_chart_set_axis_range(chart_, LV_CHART_AXIS_SECONDARY_Y, 0, g_settings.rpmScaleMax);
    rpmSer_ = lv_chart_add_series(chart_, c(ACCENT_2), LV_CHART_AXIS_SECONDARY_Y);
    speedSer_ = lv_chart_add_series(chart_, c(ACCENT), LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_all_values(chart_, rpmSer_, LV_CHART_POINT_NONE);
    lv_chart_set_all_values(chart_, speedSer_, LV_CHART_POINT_NONE);

    lv_obj_t* span = caption(card, "30 S");
    lv_obj_align(span, LV_ALIGN_TOP_RIGHT, 0, 0);
  }

  void background(uint32_t now) override {
    if (now - lastSample_ < 250) return;
    lastSample_ = now;
    float v;
    lv_chart_set_next_value(chart_, speedSer_, ch_get(Ch::SPEED, &v) ? (int32_t)units_speed_from_kmh(v) : LV_CHART_POINT_NONE);
    lv_chart_set_next_value(chart_, rpmSer_, ch_get(Ch::RPM, &v) ? (int32_t)v : LV_CHART_POINT_NONE);
    dirty_ = true;
  }

  void update(uint32_t) override {
    if (!dirty_) return;
    dirty_ = false;
    char buf[24];
    float v;
    if (ch_get(Ch::SPEED, &v)) snprintf(buf, sizeof(buf), "%d %s", (int)units_speed_from_kmh(v), units_speed());
    else strcpy(buf, "--");
    lv_label_set_text(speedVal_, buf);
    if (ch_get(Ch::RPM, &v)) snprintf(buf, sizeof(buf), "%d", (int)v);
    else strcpy(buf, "--");
    lv_label_set_text(rpmVal_, buf);
    lv_chart_set_axis_range(chart_, LV_CHART_AXIS_SECONDARY_Y, 0, g_settings.rpmScaleMax);
    lv_chart_refresh(chart_);
  }

private:
  lv_obj_t* legendItem(lv_obj_t* parent, uint32_t color, const char* name) {
    lv_obj_t* dot = lv_obj_create(parent);
    clear_frame(dot);
    lv_obj_set_size(dot, S(10), S(3));
    lv_obj_set_style_radius(dot, S(2), 0);
    lv_obj_set_style_bg_color(dot, c(color), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    caption(parent, name);
    return label(parent, text(15), TEXT, "--");
  }

  static constexpr int kPoints = 120;   // 30 s at 4 Hz
  lv_obj_t* chart_ = nullptr;
  lv_chart_series_t *speedSer_ = nullptr, *rpmSer_ = nullptr;
  lv_obj_t *speedVal_ = nullptr, *rpmVal_ = nullptr;
  uint32_t lastSample_ = 0;
  bool dirty_ = true;
};

Page* page_trend_create() { return new TrendPage(); }
