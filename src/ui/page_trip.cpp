// Trip computer: distance, time, averages, fuel.
#include "pages.h"
#include "../core/trip.h"
#include "../core/units.h"
#include <stdio.h>

using namespace theme;

class TripPage : public Page {
public:
  const char* title() const override { return "TRIP"; }

  void create(lv_obj_t* tile) override {
    static const char* caps[6] = {"DISTANCE", "DRIVE TIME", "AVG SPEED", "FUEL USED", "AVG ECONOMY", "NOW"};
    int32_t btnH = S(26);
    int32_t x[6], y[6], w, h;
    grid_layout(6, 0, btnH + S(6), x, y, &w, &h);
    for (int i = 0; i < 6; ++i) {
      cells_[i].create(tile, caps[i], w, h);
      lv_obj_set_pos(cells_[i].root, x[i], y[i]);
    }
    lv_obj_t* b = button(tile, "HOLD TO RESET TRIP", TEXT_DIM);
    lv_obj_set_height(b, btnH);
    lv_obj_set_style_pad_ver(b, 0, 0);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, L.safeY + L.safeH - btnH - (L.round ? 0 : S(4)));
    lv_obj_add_event_cb(b, [](lv_event_t*) { trip_reset(); peaks_reset(); }, LV_EVENT_LONG_PRESSED, nullptr);
  }

  void update(uint32_t now) override {
    if (now - last_ < 250) return;
    last_ = now;
    const TripData& t = trip();
    char buf[16];
    snprintf(buf, sizeof(buf), "%.1f", units_distance_from_km((float)t.distanceKm));
    cells_[0].set(buf, units_distance());
    fmt_duration(t.driveTimeMs, buf, sizeof(buf));
    cells_[1].set(buf, "");
    snprintf(buf, sizeof(buf), "%d", (int)units_speed_from_kmh(t.avgSpeedKmh()));
    cells_[2].set(buf, units_speed());
    snprintf(buf, sizeof(buf), "%.2f", units_volume_from_l((float)t.fuelL));
    cells_[3].set(buf, units_volume());
    float avg = t.avgEconomy();
    DisplayValue d = units_convert(Ch::ECONOMY, avg);
    if (avg > 0) units_format_value(d.v, d.decimals, buf, sizeof(buf)); else snprintf(buf, sizeof(buf), "--");
    cells_[4].set(buf, d.unit);

    // Instant: economy while moving, fuel flow while stationary.
    float v;
    if (ch_get(Ch::ECONOMY, &v) && ch_value(Ch::SPEED) > 3) {
      d = units_convert(Ch::ECONOMY, v);
      units_format_value(d.v, d.decimals, buf, sizeof(buf));
      cells_[5].set(buf, d.unit, ACCENT);
    } else if (ch_get(Ch::FUEL_RATE, &v)) {
      d = units_convert(Ch::FUEL_RATE, v);
      units_format_value(d.v, d.decimals, buf, sizeof(buf));
      cells_[5].set(buf, d.unit, ACCENT);
    } else {
      cells_[5].set("--", "");
    }
  }

private:
  StatCell cells_[6];
  uint32_t last_ = 0;
};

Page* page_trip_create() { return new TripPage(); }
