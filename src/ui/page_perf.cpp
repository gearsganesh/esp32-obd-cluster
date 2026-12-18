// 0-100 km/h (0-60 mph) timer + peak values.
#include "pages.h"
#include "../core/trip.h"
#include "../core/units.h"
#include "../core/settings.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

class PerfPage : public Page {
public:
  const char* title() const override { return "PERFORMANCE"; }

  void create(lv_obj_t* tile) override {
    int32_t x = L.safeX, w = L.safeW;
    int32_t top = L.safeY + S(L.round ? 0 : 6);
    int32_t cellsH = (int32_t)(L.safeH * (L.round ? 0.30f : 0.32f));
    int32_t cellsY = L.safeY + L.safeH - cellsH - (L.round ? 0 : S(6));

    head_ = caption(tile, "0-100 KM/H");
    lv_obj_set_style_text_color(head_, c(TEXT), 0);
    lv_obj_set_width(head_, L.w);
    lv_obj_set_style_text_align(head_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(head_, 0, top);

    // Timer + state line centred in the band between the heading and the cells.
    int32_t bandTop = top + lv_font_get_line_height(text(10.5f));
    int32_t band = cellsY - bandTop;
    int32_t timerPx = (int32_t)(band * 0.62f);
    const lv_font_t* tf = num_px(timerPx);
    const lv_font_t* sf = text(13);
    int32_t digitH = (int32_t)(tf->line_height * 0.62f);         // cap height of the digits
    int32_t blank = tf->line_height - tf->base_line - digitH;    // empty space above the digits
    int32_t blockH = digitH + S(8) + sf->line_height;
    int32_t y0 = bandTop + (band - blockH) / 2;

    timer_ = label(tile, tf, TEXT, "0.00");
    lv_obj_align(timer_, LV_ALIGN_TOP_MID, (x + w / 2) - L.w / 2, y0 - blank);
    secLbl_ = label(tile, text(15), TEXT_DIM, "s");
    lv_obj_align_to(secLbl_, timer_, LV_ALIGN_OUT_RIGHT_BOTTOM, S(3), -tf->base_line);

    state_ = label(tile, sf, TEXT_DIM, "");
    lv_obj_set_style_text_letter_space(state_, S(1), 0);
    lv_obj_set_width(state_, L.w);
    lv_obj_set_style_text_align(state_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state_, 0, y0 + digitH + S(8));

    int32_t gap = S(6), m = L.round ? 0 : S(6);
    int n = L.round ? 2 : 4;
    int32_t cw = (w - 2 * m - gap * (n - 1)) / n;
    const char* caps[4] = {"BEST", "LAST", "TOP SPEED", "PEAK BOOST"};
    for (int i = 0; i < n; ++i) {
      cells_[i].create(tile, caps[i], cw, cellsH);
      lv_obj_set_pos(cells_[i].root, x + m + i * (cw + gap), cellsY);
    }
    nCells_ = n;
    lv_obj_add_flag(cells_[0].root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cells_[0].root, [](lv_event_t*) { perf_reset_best(); }, LV_EVENT_LONG_PRESSED, nullptr);
  }

  void update(uint32_t now) override {
    const PerfData& p = perf();
    char buf[24];
    lv_label_set_text(head_, g_settings.units == UnitSystem::IMPERIAL ? "0-60 MPH" : "0-100 KM/H");

    float t = p.state == PerfState::RUNNING || p.state == PerfState::DONE ? p.elapsedS : 0;
    snprintf(buf, sizeof(buf), "%.2f", t);
    if (strcmp(buf, timerTxt_)) {
      strcpy(timerTxt_, buf);
      lv_label_set_text(timer_, buf);
      lv_obj_align_to(secLbl_, timer_, LV_ALIGN_OUT_RIGHT_BOTTOM, S(3), -lv_obj_get_style_text_font(timer_, LV_PART_MAIN)->base_line);
    }

    const char* st = "";
    uint32_t col = TEXT_DIM;
    switch (p.state) {
      case PerfState::WAIT_STOP: st = "COME TO A STOP TO ARM"; break;
      case PerfState::ARMED:     st = "READY  -  LAUNCH WHEN SAFE"; col = OK; break;
      case PerfState::RUNNING:   st = "TIMING..."; col = ACCENT; break;
      case PerfState::DONE:      st = p.newBest ? "NEW BEST!" : "DONE"; col = p.newBest ? OK : TEXT; break;
    }
    lv_label_set_text(state_, st);
    lv_obj_set_style_text_color(state_, c(col), 0);
    lv_obj_set_style_text_color(timer_, c(p.state == PerfState::RUNNING ? ACCENT : TEXT), 0);
    if (p.bestS > 0) snprintf(buf, sizeof(buf), "%.2f", p.bestS); else strcpy(buf, "--");
    cells_[0].set(buf, "s", p.newBest ? OK : TEXT);
    if (p.lastS > 0) snprintf(buf, sizeof(buf), "%.2f", p.lastS); else strcpy(buf, "--");
    cells_[1].set(buf, "s");
    if (nCells_ > 2) {
      const PeakData& pk = peaks();
      snprintf(buf, sizeof(buf), "%d", (int)units_speed_from_kmh(pk.speed));
      cells_[2].set(buf, units_speed());
      if (pk.boost > -999) {
        DisplayValue d = units_convert(Ch::BOOST, pk.boost);
        units_format_value(d.v, d.decimals, buf, sizeof(buf));
        cells_[3].set(buf, d.unit);
      } else {
        cells_[3].set("--", "");
      }
    }
  }

private:
  lv_obj_t *head_ = nullptr, *timer_ = nullptr, *state_ = nullptr, *secLbl_ = nullptr;
  StatCell cells_[4];
  int nCells_ = 0;
  char timerTxt_[12] = "";
};

Page* page_perf_create() { return new PerfPage(); }
