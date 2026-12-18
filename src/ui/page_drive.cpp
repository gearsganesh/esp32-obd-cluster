// Main driving view: 270 deg RPM arc + tick scale, big digital speed,
// shift-light strip, and four (rect) or two (round) side metrics.
#include "pages.h"
#include "../core/settings.h"
#include "../core/units.h"
#include "../core/platform.h"
#include "../obd/obd.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

using namespace theme;

static const char* kRpmLabels[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", nullptr};

class DrivePage : public Page {
public:
  const char* title() const override { return "DRIVE"; }
  bool ownsStatus() const override { return true; }

  void create(lv_obj_t* tile) override {
    tile_ = tile;
    rpmMax_ = g_settings.rpmScaleMax;

    int32_t gaugeTop;
    if (L.round) {
      R_ = L.r - S(5);
      cx_ = L.cx; cy_ = L.cy;
    } else {
      gaugeTop = L.statusH + S(15);
      int32_t avail = L.h - L.dotsH - gaugeTop;
      R_ = (int32_t)fminf(avail / 1.70f, L.w * 0.285f);
      cx_ = L.cx;
      cy_ = gaugeTop + R_;
    }
    arcW_ = L.round ? S(13) : S(11);

    buildArc();
    buildScale();
    buildCenter();
    if (!L.round) buildShiftStrip();
    buildMetrics();
    sweepStart_ = plat_millis();
  }

  void onShow() override { lastRpmShown_ = -1; }

  void update(uint32_t now) override {
    if (g_settings.rpmScaleMax != rpmMax_ || g_settings.redlineRpm != redline_) {   // settings changed
      rpmMax_ = g_settings.rpmScaleMax;
      configureScale();
    }

    // Boot sweep, then smoothed live RPM.
    float target = ch_value(Ch::RPM, 0);
    uint32_t t = now - sweepStart_;
    bool sweeping = t < 1700;
    if (sweeping) {
      float p = t < 750 ? t / 750.0f : (t < 950 ? 1.0f : 1.0f - (t - 950) / 750.0f);
      p = p < 0 ? 0 : p;
      target = rpmMax_ * (p * p * (3 - 2 * p));   // smoothstep
      dispRpm_ = target;
    } else {
      dispRpm_ += (target - dispRpm_) * 0.38f;
      if (fabsf(target - dispRpm_) < 4) dispRpm_ = target;
    }

    int32_t shown = (int32_t)dispRpm_;
    if (abs(shown - lastRpmShown_) >= 8 || (shown == 0 && lastRpmShown_ != 0)) {
      lastRpmShown_ = shown;
      lv_arc_set_value(arc_, shown);
      lv_arc_set_value(glow_, shown);
    }

    // Colour state: normal / shift / over redline (flashing).
    bool flash = (now / 90) % 2;
    // Arc follows the sporty rpm gradient (ice -> green -> amber -> red), flashing over redline.
    uint32_t col = sweeping ? ACCENT : rpm_color(dispRpm_, g_settings.shiftRpm, g_settings.redlineRpm);
    if (!sweeping && dispRpm_ >= g_settings.redlineRpm) col = flash ? CRIT : SHIFT;
    if (col != arcColor_) {
      arcColor_ = col;
      lv_obj_set_style_arc_color(arc_, c(col), LV_PART_INDICATOR);
      lv_obj_set_style_arc_color(glow_, c(col), LV_PART_INDICATOR);
    }
    updateShiftStrip(sweeping ? dispRpm_ * g_settings.shiftRpm / rpmMax_ : dispRpm_, now);

    // RPM readout
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", ch_fresh(Ch::RPM) || sweeping ? (int)(lroundf(dispRpm_ / 10.0f) * 10) : 0);
    if (!ch_fresh(Ch::RPM) && !sweeping) strcpy(buf, "----");
    setText(rpmLbl_, rpmTxt_, buf);

    // Speed
    float kmh;
    if (ch_get(Ch::SPEED, &kmh)) snprintf(buf, sizeof(buf), "%d", (int)lroundf(units_speed_from_kmh(kmh)));
    else strcpy(buf, "--");
    setText(speedLbl_, speedTxt_, buf);
    const char* su = units_speed();
    if (su != speedUnit_) { speedUnit_ = su; lv_label_set_text(speedUnitLbl_, su); }

    for (int i = 0; i < nMetrics_; ++i) metrics_[i].update();

    if (statusLbl_ && now - lastStatus_ > 300) {
      lastStatus_ = now;
      ObdStatus st;
      obd_get_status(&st);
      const char* txt = obd_state_text(st.state);
      float v;
      if (ch_get(Ch::VOLTAGE, &v)) snprintf(buf, sizeof(buf), "%.1fV", v);
      else strcpy(buf, "");
      char line[48];
      snprintf(line, sizeof(line), LV_SYMBOL_BLUETOOTH " %s   %s", txt, buf);
      lv_label_set_text(statusLbl_, line);
      uint32_t sc = st.state == LinkState::ONLINE ? OK : st.state == LinkState::NO_ECU ? WARN : TEXT_FAINT;
      lv_obj_set_style_text_color(statusLbl_, c(sc), 0);
    }
  }

private:
  static void setText(lv_obj_t* l, char* cache, const char* txt) {
    if (strcmp(cache, txt)) { strcpy(cache, txt); lv_label_set_text(l, txt); }
  }

  lv_obj_t* makeArc(int32_t radius, int32_t width) {
    lv_obj_t* a = lv_arc_create(tile_);
    lv_obj_remove_style_all(a);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(a, radius * 2, radius * 2);
    lv_obj_set_pos(a, cx_ - radius, cy_ - radius);
    lv_arc_set_bg_angles(a, 135, 45);
    lv_arc_set_rotation(a, 0);
    lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(a, false, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(a, false, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
    return a;
  }

  void buildArc() {
    // Soft glow: a wider, translucent copy of the indicator behind the main arc.
    glow_ = makeArc(R_ + S(3), arcW_ + S(6));
    lv_obj_set_style_arc_opa(glow_, LV_OPA_20, LV_PART_INDICATOR);
    lv_arc_set_range(glow_, 0, rpmMax_);

    arc_ = makeArc(R_, arcW_);
    lv_obj_set_style_arc_opa(arc_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc_, c(SURFACE2), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc_, c(ACCENT), LV_PART_INDICATOR);
    lv_arc_set_range(arc_, 0, rpmMax_);
    lv_arc_set_value(arc_, 0);

    // Thin red band marking the redline zone just inside the main arc.
    red_ = makeArc(R_ - arcW_ - S(2), S(2));
    lv_obj_set_style_arc_color(red_, c(CRIT), LV_PART_INDICATOR);
  }

  void buildScale() {
    int32_t sr = R_ - arcW_ - S(5);
    scale_ = lv_scale_create(tile_);
    lv_obj_set_size(scale_, sr * 2, sr * 2);
    lv_obj_set_pos(scale_, cx_ - sr, cy_ - sr);
    lv_scale_set_mode(scale_, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_angle_range(scale_, 270);
    lv_scale_set_rotation(scale_, 135);
    lv_obj_set_style_bg_opa(scale_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_arc_opa(scale_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(scale_, 0, LV_PART_MAIN);

    lv_obj_set_style_line_color(scale_, c(TEXT_DIM), LV_PART_INDICATOR);
    lv_obj_set_style_line_width(scale_, S(2), LV_PART_INDICATOR);
    lv_obj_set_style_length(scale_, S(7), LV_PART_INDICATOR);
    lv_obj_set_style_text_font(scale_, text(L.round ? 13 : 12), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(scale_, c(TEXT_DIM), LV_PART_INDICATOR);
    lv_obj_set_style_pad_radial(scale_, S(3), LV_PART_INDICATOR);

    lv_obj_set_style_line_color(scale_, c(TEXT_FAINT), LV_PART_ITEMS);
    lv_obj_set_style_line_width(scale_, S(1) > 0 ? S(1) : 1, LV_PART_ITEMS);
    lv_obj_set_style_length(scale_, S(4), LV_PART_ITEMS);

    lv_style_init(&redStyle_);
    lv_style_set_line_color(&redStyle_, c(CRIT));
    lv_style_set_text_color(&redStyle_, c(CRIT));
    lv_style_set_line_width(&redStyle_, S(2));
    lv_style_init(&redMinor_);
    lv_style_set_line_color(&redMinor_, c(CRIT));
    lv_style_set_line_opa(&redMinor_, LV_OPA_70);
    lv_style_set_line_width(&redMinor_, S(1) > 0 ? S(1) : 1);
    section_ = lv_scale_add_section(scale_);
    lv_scale_set_section_style_indicator(scale_, section_, &redStyle_);
    lv_scale_set_section_style_items(scale_, section_, &redMinor_);
    configureScale();
  }

  void configureScale() {
    int thousands = rpmMax_ / 1000;
    if (thousands > 12) thousands = 12;
    rpmMax_ = thousands * 1000;
    // Ticks every 250 rpm (500 above 9k), labels every 1000.
    int per = thousands > 9 ? 2 : 4;
    lv_scale_set_range(scale_, 0, rpmMax_ / 10);
    lv_scale_set_total_tick_count(scale_, thousands * per + 1);
    lv_scale_set_major_tick_every(scale_, per);
    lv_scale_set_label_show(scale_, true);
    lv_scale_set_text_src(scale_, kRpmLabels);
    redline_ = g_settings.redlineRpm;
    lv_scale_set_section_range(scale_, section_, redline_ / 10, rpmMax_ / 10);

    lv_arc_set_range(arc_, 0, rpmMax_);
    lv_arc_set_range(glow_, 0, rpmMax_);
    lv_arc_set_range(red_, 0, rpmMax_);
    // Indicator angles for the redline band (bg angles fixed at 135..45)
    float a0 = 135 + 270.0f * g_settings.redlineRpm / rpmMax_;
    if (a0 >= 360) a0 -= 360;
    lv_arc_set_angles(red_, (lv_value_precise_t)a0, 45);
  }

  void buildCenter() {
    int32_t speedPx = (int32_t)(R_ * (L.round ? 0.62f : 0.66f));
    speedLbl_ = label(tile_, num_px(speedPx), TEXT, "0");
    lv_obj_set_style_text_letter_space(speedLbl_, -S(1), 0);
    lv_obj_align(speedLbl_, LV_ALIGN_CENTER, cx_ - L.w / 2, cy_ - L.h / 2 - (int32_t)(R_ * (L.round ? 0.24f : 0.10f)));
    speedUnitLbl_ = label(tile_, text_px((int32_t)(R_ * 0.13f)), TEXT_DIM, units_speed());
    lv_obj_set_style_text_letter_space(speedUnitLbl_, S(1), 0);
    lv_obj_align_to(speedUnitLbl_, speedLbl_, LV_ALIGN_OUT_BOTTOM_MID, 0, -(int32_t)(speedPx * 0.10f));

    // RPM readout sits in the opening at the bottom of the arc.
    int32_t rpmPx = (int32_t)(R_ * 0.22f);
    lv_obj_t* box = lv_obj_create(tile_);
    clear_frame(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(box, S(4), 0);
    rpmLbl_ = label(box, num_px(rpmPx), TEXT, "0");
    lv_obj_t* u = label(box, text_px(imax(rpmPx / 2, S(10))), TEXT_DIM, "RPM");
    lv_obj_set_style_pad_bottom(u, rpmPx / 7, 0);
    lv_obj_set_style_text_letter_space(u, S(1), 0);
    lv_obj_align(box, LV_ALIGN_CENTER, cx_ - L.w / 2, cy_ - L.h / 2 + (int32_t)(R_ * (L.round ? 0.60f : 0.60f)));

    if (L.round) {
      statusLbl_ = label(tile_, text(12), TEXT_FAINT, "");
      lv_obj_set_style_text_letter_space(statusLbl_, S(1), 0);
      lv_obj_align(statusLbl_, LV_ALIGN_CENTER, 0, (int32_t)(R_ * 0.79f));
    }
  }

  void buildShiftStrip() {
    int32_t gap = S(3);
    int32_t total = (int32_t)(R_ * 1.5f);
    int32_t lw = (total - gap * (kLeds - 1)) / kLeds;
    total = lw * kLeds + gap * (kLeds - 1);
    int32_t x0 = cx_ - total / 2;
    int32_t y = L.statusH + S(5);
    for (int i = 0; i < kLeds; ++i) {
      lv_obj_t* d = lv_obj_create(tile_);
      clear_frame(d);
      lv_obj_set_size(d, lw, S(5));
      lv_obj_set_pos(d, x0 + i * (lw + gap), y);
      lv_obj_set_style_radius(d, S(2), 0);
      lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(d, c(SURFACE2), 0);
      leds_[i] = d;
      ledColor_[i] = SURFACE2;
    }
  }

  void updateShiftStrip(float rpm, uint32_t now) {
    if (L.round) return;
    float shift = g_settings.shiftRpm;
    float start = shift - 2200;
    bool flash = rpm >= shift;
    for (int i = 0; i < kLeds; ++i) {
      uint32_t on = i < 4 ? OK : (i < 7 ? WARN : SHIFT);
      uint32_t col;
      if (flash) col = (now / 80) % 2 ? SHIFT : SURFACE2;
      else col = rpm >= start + (i + 1) * (shift - start) / (kLeds + 1) ? on : SURFACE2;
      if (col != ledColor_[i]) {
        ledColor_[i] = col;
        lv_obj_set_style_bg_color(leds_[i], c(col), 0);
      }
    }
  }

  void buildMetrics() {
    struct M { Ch ch; const char* name; };
    static const M kRect[4] = {{Ch::COOLANT, "WATER"}, {Ch::IAT, "INTAKE"}, {Ch::AFR, "AFR"}, {Ch::BOOST, "BOOST"}};
    static const M kRound[2] = {{Ch::COOLANT, "WATER"}, {Ch::AFR, "AFR"}};
    if (!L.round) {
      nMetrics_ = 4;
      int32_t colW = cx_ - R_ - S(14);
      int32_t mh = (int32_t)(R_ * 0.62f);
      int32_t ys[2] = {cy_ - (int32_t)(R_ * 0.74f), cy_ + (int32_t)(R_ * 0.10f)};
      for (int i = 0; i < 4; ++i) {
        bool right = i >= 2;
        metrics_[i].create(tile_, kRect[i].ch, colW, mh, false, kRect[i].name, right);
        lv_obj_set_pos(metrics_[i].root, right ? L.w - S(8) - colW : S(8), ys[i % 2]);
      }
    } else {
      nMetrics_ = 2;
      int32_t mw = (int32_t)(R_ * 0.40f), mh = (int32_t)(R_ * 0.27f);
      int32_t y = cy_ + (int32_t)(R_ * 0.13f);
      metrics_[0].create(tile_, kRound[0].ch, mw, mh, false, kRound[0].name, true);
      lv_obj_set_pos(metrics_[0].root, cx_ - mw - S(12), y);
      metrics_[1].create(tile_, kRound[1].ch, mw, mh, false, kRound[1].name, false);
      lv_obj_set_pos(metrics_[1].root, cx_ + S(12), y);
    }
  }

  static constexpr int kLeds = 12;
  lv_obj_t* tile_ = nullptr;
  lv_obj_t *arc_ = nullptr, *glow_ = nullptr, *red_ = nullptr, *scale_ = nullptr;
  lv_scale_section_t* section_ = nullptr;
  lv_style_t redStyle_, redMinor_;
  lv_obj_t *speedLbl_ = nullptr, *speedUnitLbl_ = nullptr, *rpmLbl_ = nullptr, *statusLbl_ = nullptr;
  lv_obj_t* leds_[kLeds] = {};
  uint32_t ledColor_[kLeds] = {};
  MetricTile metrics_[4];
  int nMetrics_ = 0;
  int32_t R_ = 100, cx_ = 160, cy_ = 120, arcW_ = 10;
  int rpmMax_ = 8000;
  int redline_ = 0;
  float dispRpm_ = 0;
  int32_t lastRpmShown_ = -1;
  uint32_t arcColor_ = ACCENT;
  uint32_t sweepStart_ = 0, lastStatus_ = 0;
  char speedTxt_[8] = "", rpmTxt_[8] = "";
  const char* speedUnit_ = nullptr;
};

Page* page_drive_create() { return new DrivePage(); }
