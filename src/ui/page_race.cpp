// "Race ECU" page, ported from the Gearsmotortune head-unit app (DashView.race,
// dark mode): standalone-ECU style dash with
//   - 15-LED shift-light strip (green / amber / red, all flash blue at shift point)
//   - rising-height segmented bar tach with 1000 rpm scale, redline in red
//   - three panels: SPEED | GEAR (estimated) | RPM
//   - eight channel tiles (2 x 4) with unit, value, fill bar; flash red on warning
// Full-screen: draws its own link status, no global status bar.
#include "pages.h"
#include "../core/settings.h"
#include "../core/units.h"
#include "../core/platform.h"
#include "../obd/obd.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

using namespace theme;

namespace {

// Etios Liva drivetrain, as configured in the head-unit app (Ase.kt).
constexpr float kGearRatios[] = {3.545f, 1.904f, 1.31f, 0.914f, 0.757f};
constexpr int kGears = sizeof(kGearRatios) / sizeof(kGearRatios[0]);
constexpr float kFinalDrive = 3.459f;
constexpr float kTyreCircM = 1.86f;
constexpr int32_t kShiftFlashOffset = 500;   // app default: shift 3800, flash 4300

constexpr int kLeds = 15;
constexpr int kSegs = 48;

// Ink = white at the given alpha over the black background (app's ink(a)).
constexpr uint32_t ink(uint8_t a) { return (uint32_t)a * 0x010101u; }

// Tile channels in the app's default slot order.
struct TileDef { Ch ch; const char* label; };
const TileDef kTiles[8] = {
  {Ch::COOLANT, "WATER"}, {Ch::VOLTAGE, "BATTERY"}, {Ch::THROTTLE, "THROTTLE"}, {Ch::LOAD, "LOAD"},
  {Ch::IAT, "INTAKE"},    {Ch::MAP, "MAP"},         {Ch::TIMING, "IGN"},        {Ch::ECONOMY, "KM/L"},
};

struct Tile {
  lv_obj_t *root, *lbl, *unit, *val, *barBg, *bar, *stripe;
  uint32_t lastCol = 0;
  int32_t barW;
  char last[12];
  int8_t warnState = -1;
  int32_t lastFill = -1;
  const char* lastUnit = nullptr;
};

class RacePage : public Page {
public:
  const char* title() const override { return "RACE ECU"; }
  bool ownsStatus() const override { return true; }
  bool fullScreen() const override { return !L.round; }

  void create(lv_obj_t* tile) override {
    tile_ = tile;
    lv_obj_set_style_bg_color(tile, c(BG), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);

    const int32_t w = L.w, h = L.h;
    // Vertical budget (240 px reference): LEDs | bar tach | scale | panels | tiles | page dots
    ledY_ = S(9);
    barX0_ = (int32_t)(w * 0.025f);
    barX1_ = w - barX0_;
    barTop_ = S(20);
    barBot_ = S(52);
    scaleY_ = barBot_ + S(2);
    panTop_ = S(70);
    panBot_ = S(141);
    tileTop_ = S(146);
    tileBot_ = h - L.dotsH;

    buildLeds();
    buildBar();
    buildScale();
    buildPanels();
    buildTiles();
    sweepStart_ = plat_millis();
  }

  void onShow() override { lastSeg_ = -2; }

  void update(uint32_t now) override {
    if (g_settings.rpmScaleMax != rpmMax_ || g_settings.redlineRpm != redline_ ||
        g_settings.shiftRpm != shift_) {
      buildScale();
      lastSeg_ = -2;
    }

    // Boot sweep (needle check), then smoothed rpm.
    bool rpmOk = ch_fresh(Ch::RPM);
    float target = rpmOk ? ch_value(Ch::RPM) : 0;
    uint32_t t = now - sweepStart_;
    bool sweeping = t < 1700;
    if (sweeping) {
      float p = t < 750 ? t / 750.0f : (t < 950 ? 1.0f : 1.0f - (t - 950) / 750.0f);
      if (p < 0) p = 0;
      rpm_ = rpmMax_ * (p * p * (3 - 2 * p));
    } else {
      rpm_ += (target - rpm_) * 0.38f;
      if (fabsf(target - rpm_) < 4) rpm_ = target;
    }

    bool flashOn = updateLeds(rpmOk || sweeping, now);
    updateBar();

    char buf[16];
    // SPEED
    float kmh;
    bool spdOk = ch_get(Ch::SPEED, &kmh);
    if (spdOk) {
      snprintf(buf, sizeof(buf), "%d", (int)lroundf(units_speed_from_kmh(kmh)));
      if (kmh > peakKmh_) peakKmh_ = kmh;
    } else {
      strcpy(buf, "--");
    }
    setText(speedVal_, speedTxt_, buf);
    const char* su = units_speed();
    if (su != speedUnit_) {
      speedUnit_ = su;
      char up[8];
      size_t i = 0;
      for (; su[i] && i < sizeof(up) - 1; ++i) up[i] = (char)toupper((unsigned char)su[i]);
      up[i] = 0;
      lv_label_set_text(speedUnitLbl_, up);
    }
    snprintf(buf, sizeof(buf), "PEAK %d", (int)lroundf(units_speed_from_kmh(peakKmh_)));
    setText(speedFoot_, speedFootTxt_, buf);

    // RPM
    if (rpmOk || sweeping) {
      snprintf(buf, sizeof(buf), "%d", (int)(lroundf(rpm_ / 10.0f) * 10));
      if (!sweeping && target > peakRpm_) peakRpm_ = target;
    } else {
      strcpy(buf, "--");
    }
    setText(rpmVal_, rpmTxt_, buf);
    uint32_t zc = rpmColor(rpm_);
    if (zc != rpmZone_) {
      rpmZone_ = zc;
      lv_obj_set_style_text_color(rpmCap_, c(zc), 0);
      lv_obj_set_style_bg_color(rpmStrip_, c(zc), 0);
    }
    uint32_t rc = (!sweeping && rpm_ >= g_settings.redlineRpm) ? CRIT : TEXT;
    if (rc != rpmColor_) { rpmColor_ = rc; lv_obj_set_style_text_color(rpmVal_, c(rc), 0); }
    snprintf(buf, sizeof(buf), "PEAK %d", (int)peakRpm_);
    setText(rpmFoot_, rpmFootTxt_, buf);

    // GEAR (estimated from rpm/speed with the Liva ratios)
    int g = estimateGear(rpmOk ? target : 0, spdOk ? kmh : -1, now);
    if (g > 0) snprintf(buf, sizeof(buf), "%d", g);
    else if (rpmOk && spdOk && kmh < 3) strcpy(buf, "N");
    else strcpy(buf, "-");
    setText(gearVal_, gearTxt_, buf);
    uint32_t gc = flashOn ? CRIT : TEXT;
    if (gc != gearColor_) { gearColor_ = gc; lv_obj_set_style_text_color(gearVal_, c(gc), 0); }

    // Link status line under the gear when there's no rpm (app: statusLine()).
    if (now - lastStatus_ > 300) {
      lastStatus_ = now;
      ObdStatus st;
      obd_get_status(&st);
      const char* txt;
      uint32_t col;
      if (sweeping) { txt = "GAUGE CHECK"; col = WARN; }
      else if (st.state == LinkState::ONLINE) { txt = "ONLINE"; col = OK; }
      else { txt = obd_state_text(st.state); col = WARN; }
      setText(gearFoot_, gearFootTxt_, txt);
      if (col != footColor_) { footColor_ = col; lv_obj_set_style_text_color(gearFoot_, c(col), 0); }
    }

    bool blink = (now / 300) % 2 == 0;
    for (int i = 0; i < 8; ++i) updateTile(i, blink);
  }

private:
  // ---------------------------------------------------------------- helpers
  static void setText(lv_obj_t* l, char* cache, const char* txt) {
    if (strcmp(cache, txt)) { strncpy(cache, txt, 15); cache[15] = 0; lv_label_set_text(l, txt); }
  }

  lv_obj_t* rect(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t col, int32_t radius = 0) {
    lv_obj_t* o = lv_obj_create(parent);
    clear_frame(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, c(col), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
  }

  lv_obj_t* panelBox(int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t* p = rect(tile_, x, y, w, h, SURFACE, S(7));
    lv_obj_set_style_border_color(p, c(LINE), 0);
    lv_obj_set_style_border_width(p, 1, 0);
    return p;
  }

  // Short coloured strip along the top edge of a panel.
  lv_obj_t* accentStrip(lv_obj_t* panel, int32_t panelW, uint32_t col) {
    int32_t inset = S(8);
    return rect(panel, inset, 0, panelW - 2 * inset - 2, imax(2, S(2)), col, S(1));
  }

  lv_obj_t* spaced(lv_obj_t* parent, const lv_font_t* f, uint32_t col, const char* txt) {
    lv_obj_t* l = label(parent, f, col, txt);
    lv_obj_set_style_text_letter_space(l, S(1), 0);
    return l;
  }

  // ---------------------------------------------------------------- shift LEDs
  void buildLeds() {
    int32_t span = (int32_t)(L.w * 0.62f);
    int32_t x0 = (L.w - span) / 2;
    ledR_ = imax(S(4), 3);
    for (int i = 0; i < kLeds; ++i) {
      int32_t x = x0 + (int32_t)((i + 0.5f) * span / kLeds);
      // halo (only visible when lit)
      lv_obj_t* halo = rect(tile_, x - ledR_ * 2, ledY_ - ledR_ * 2, ledR_ * 4, ledR_ * 4, BG, LV_RADIUS_CIRCLE);
      lv_obj_set_style_bg_opa(halo, LV_OPA_TRANSP, 0);
      lv_obj_t* led = rect(tile_, x - ledR_, ledY_ - ledR_, ledR_ * 2, ledR_ * 2, ink(40), LV_RADIUS_CIRCLE);
      leds_[i] = led;
      halos_[i] = halo;
      ledCol_[i] = i < kLeds / 3 ? 0x33E07A : (i < kLeds * 2 / 3 ? 0xFFB020 : 0xFF2D3A);
      ledState_[i] = 0;
    }
  }

  // Returns true while the shift-point flash is in its "on" phase.
  bool updateLeds(bool rpmOk, uint32_t now) {
    float start = g_settings.shiftRpm;
    float flashAt = start + kShiftFlashOffset;
    float prog = (rpm_ - start) / (flashAt - start);
    prog = prog < 0 ? 0 : (prog > 1 ? 1 : prog);
    int lit = (!rpmOk || rpm_ < start) ? 0 : (int)ceilf(kLeds * prog);
    bool flash = rpmOk && rpm_ >= flashAt;
    bool blinkOn = (now / 70) % 2 == 0;
    for (int i = 0; i < kLeds; ++i) {
      bool on = flash ? blinkOn : i < lit;
      uint32_t col = flash ? SHIFT_FLASH : ledCol_[i];
      uint32_t state = on ? col : 1;   // 1 = off (no real colour is 0x000001)
      if (state == ledState_[i]) continue;
      ledState_[i] = state;
      lv_obj_set_style_bg_color(leds_[i], c(on ? col : ink(40)), 0);
      if (on) {
        lv_obj_set_style_bg_color(halos_[i], c(col), 0);
        lv_obj_set_style_bg_opa(halos_[i], 70, 0);
      } else {
        lv_obj_set_style_bg_opa(halos_[i], LV_OPA_TRANSP, 0);
      }
    }
    return flash && blinkOn;
  }

  // ---------------------------------------------------------------- bar tach
  void buildBar() {
    float sw = (float)(barX1_ - barX0_) / kSegs;
    int32_t gap = imax(1, S(1));
    for (int i = 0; i < kSegs; ++i) {
      float f0 = (float)i / kSegs;
      int32_t hh = (int32_t)((barBot_ - barTop_) * (0.55f * f0 + 0.45f));
      int32_t x = barX0_ + (int32_t)(i * sw);
      int32_t xe = barX0_ + (int32_t)((i + 1) * sw) - gap;
      segs_[i] = rect(tile_, x, barBot_ - hh, imax(1, xe - x), hh, ink(26));
      segCol_[i] = 0;
    }
  }

  // Sporty gradient: ice -> green -> amber (shift point) -> red (redline).
  uint32_t rpmColor(float v) const {
    return rpm_color(v, (float)g_settings.shiftRpm, (float)g_settings.redlineRpm);
  }

  void updateBar() {
    float frac = rpm_ / rpmMax_;
    int on = (int)ceilf(frac * kSegs - 0.0001f);
    if (on == lastSeg_) return;
    lastSeg_ = on;
    for (int i = 0; i < kSegs; ++i) {
      uint32_t col = i < on ? rpmColor(rpmMax_ * (float)i / kSegs) : ink(26);
      if (col == segCol_[i]) continue;
      segCol_[i] = col;
      lv_obj_set_style_bg_color(segs_[i], c(col), 0);
    }
  }

  void buildScale() {
    rpmMax_ = g_settings.rpmScaleMax;
    redline_ = g_settings.redlineRpm;
    shift_ = g_settings.shiftRpm;
    if (rpmMax_ < 1000) rpmMax_ = 1000;
    for (int i = 0; i < nScale_; ++i) lv_obj_delete(scale_[i]);
    nScale_ = 0;
    const lv_font_t* f = text(11);
    for (int v = 0; v <= rpmMax_ && nScale_ < kMaxScale - 1; v += 1000) {
      int32_t x = barX0_ + (int32_t)((float)(barX1_ - barX0_) * v / rpmMax_);
      uint32_t col = v >= redline_ ? 0xFF3C46 : ink(170);
      scale_[nScale_++] = rect(tile_, x - 1, scaleY_, 2, S(4), col);
      char buf[4];
      snprintf(buf, sizeof(buf), "%d", v / 1000);
      lv_obj_t* l = label(tile_, f, col, buf);
      lv_obj_update_layout(l);
      lv_obj_set_pos(l, x - lv_obj_get_width(l) / 2, scaleY_ + S(4));
      scale_[nScale_++] = l;
    }
    // re-colour the bar on the next frame
    for (int i = 0; i < kSegs; ++i) segCol_[i] = 0;
    lastSeg_ = -2;
  }

  // ---------------------------------------------------------------- panels
  void buildPanels() {
    const int32_t w = L.w;
    int32_t ph = panBot_ - panTop_;
    int32_t pad = S(7);
    const lv_font_t* capF = text(11);
    const lv_font_t* footF = text(11);

    // SPEED
    lv_obj_t* p = panelBox((int32_t)(w * 0.025f), panTop_, (int32_t)(w * 0.305f), ph);
    accentStrip(p, (int32_t)(w * 0.305f), C_ICE);
    lv_obj_t* cap = spaced(p, capF, C_ICE, "SPEED");
    lv_obj_align(cap, LV_ALIGN_TOP_LEFT, pad, S(4));
    speedVal_ = label(p, num(46), TEXT, "--");
    lv_obj_align(speedVal_, LV_ALIGN_RIGHT_MID, -pad, S(1));
    speedUnitLbl_ = spaced(p, footF, TEXT_DIM, "KM/H");
    lv_obj_align(speedUnitLbl_, LV_ALIGN_BOTTOM_RIGHT, -pad, -S(3));
    speedFoot_ = label(p, footF, TEXT_DIM, "");
    lv_obj_align(speedFoot_, LV_ALIGN_BOTTOM_LEFT, pad, -S(3));

    // GEAR
    p = panelBox((int32_t)(w * 0.36f), panTop_, (int32_t)(w * 0.28f), ph);
    accentStrip(p, (int32_t)(w * 0.28f), C_GOLD);
    cap = spaced(p, capF, C_GOLD, "GEAR est.");
    lv_obj_align(cap, LV_ALIGN_TOP_LEFT, pad, S(4));
    gearVal_ = label(p, num(58), TEXT, "-");
    lv_obj_align(gearVal_, LV_ALIGN_CENTER, 0, S(2));
    gearFoot_ = spaced(p, text(10), WARN, "");
    lv_obj_align(gearFoot_, LV_ALIGN_BOTTOM_MID, 0, -S(3));

    // RPM
    p = panelBox((int32_t)(w * 0.67f), panTop_, (int32_t)(w * 0.305f), ph);
    rpmStrip_ = accentStrip(p, (int32_t)(w * 0.305f), C_ICE);
    cap = spaced(p, capF, C_ICE, "RPM");
    rpmCap_ = cap;
    lv_obj_align(cap, LV_ALIGN_TOP_LEFT, pad, S(4));
    rpmVal_ = label(p, num(40), TEXT, "--");
    lv_obj_align(rpmVal_, LV_ALIGN_RIGHT_MID, -pad, S(1));
    rpmFoot_ = label(p, footF, TEXT_DIM, "");
    lv_obj_align(rpmFoot_, LV_ALIGN_BOTTOM_LEFT, pad, -S(3));
  }

  // ---------------------------------------------------------------- tiles
  void buildTiles() {
    const int32_t w = L.w;
    int32_t gap = imax(2, (int32_t)(w * 0.012f));
    int32_t x0 = (int32_t)(w * 0.025f);
    int32_t tw = ((w - 2 * x0) - 3 * gap) / 4;
    int32_t th = ((tileBot_ - tileTop_) - gap) / 2;
    int32_t pad = S(5);
    for (int i = 0; i < 8; ++i) {
      int col = i % 4, row = i / 4;
      Tile& t = tiles_[i];
      t.root = panelBox(x0 + col * (tw + gap), tileTop_ + row * (th + gap), tw, th);
      lv_obj_set_style_radius(t.root, S(6), 0);
      uint32_t idc = ch_color(kTiles[i].ch);
      t.stripe = rect(t.root, 0, S(4), imax(2, S(3)), th - S(8), idc, S(1));
      t.lbl = label(t.root, text(10), idc, kTiles[i].label);
      lv_obj_set_pos(t.lbl, pad + S(2), S(2));
      t.unit = label(t.root, text(10), TEXT_DIM, "");
      t.val = label(t.root, num(22), TEXT, "--");   // <26 px: same typeface, text family
      lv_obj_align(t.val, LV_ALIGN_BOTTOM_RIGHT, -pad, -S(4));
      t.barW = tw - 2 * pad;
      t.barBg = rect(t.root, pad, th - S(4), t.barW, imax(2, S(2)), ink(30));
      t.bar = rect(t.root, pad, th - S(4), 0, imax(2, S(2)), idc);
      t.last[0] = 0;
    }
  }

  void updateTile(int i, bool blink) {
    Tile& t = tiles_[i];
    Ch ch = kTiles[i].ch;
    const ChannelInfo& info = ch_info(ch);
    float v;
    bool ok = ch_get(ch, &v);
    char buf[12];
    const char* unit;
    float frac = 0;

    if (ch == Ch::ECONOMY) {             // canonical L/100km -> km/L like the app
      unit = "km/L";
      if (ok && v > 0.1f) {
        float kmpl = 100.0f / v;
        if (kmpl > 99) kmpl = 99;
        snprintf(buf, sizeof(buf), "%.1f", kmpl);
        frac = kmpl / 40.0f;
      } else {
        strcpy(buf, "--");
        ok = false;
      }
    } else {
      DisplayValue d = units_convert(ch, ok ? v : 0);
      unit = d.unit;
      if (ok) {
        units_format_value(d.v, d.decimals, buf, sizeof(buf));
        frac = (v - info.min) / (info.max - info.min);
      } else {
        strcpy(buf, "--");
      }
    }
    frac = frac < 0 ? 0 : (frac > 1 ? 1 : frac);

    bool warn = ok && ch != Ch::ECONOMY && ch_level(ch, v) >= Level::WARN;
    int8_t ws = warn ? (blink ? 2 : 1) : 0;

    if (strcmp(t.last, buf)) {
      strcpy(t.last, buf);
      lv_label_set_text(t.val, buf);
    }
    if (unit != t.lastUnit) {
      t.lastUnit = unit;
      lv_label_set_text(t.unit, unit);
      lv_obj_align(t.unit, LV_ALIGN_TOP_RIGHT, -S(5), S(2));
    }
    int32_t fill = (int32_t)(t.barW * frac);
    if (fill != t.lastFill) {
      t.lastFill = fill;
      lv_obj_set_width(t.bar, fill);
    }
    // Channel colour: state-based for water / battery / intake, identity otherwise.
    uint32_t col = warn ? 0xFFFFFF : (ok && ch != Ch::ECONOMY ? ch_value_color(ch, v) : ch_color(ch));
    if (ws != t.warnState || col != t.lastCol) {
      t.warnState = ws;
      t.lastCol = col;
      lv_obj_set_style_bg_color(t.root, c(ws == 2 ? WARN_FILL : SURFACE), 0);
      lv_obj_set_style_border_color(t.root, c(warn ? CRIT : LINE), 0);
      lv_obj_set_style_text_color(t.lbl, c(col), 0);
      lv_obj_set_style_text_color(t.val, c(warn ? 0xFFFFFF : TEXT), 0);
      lv_obj_set_style_bg_color(t.bar, c(col), 0);
      lv_obj_set_style_bg_color(t.stripe, c(col), 0);
    }
  }

  // ---------------------------------------------------------------- gear estimate
  // Same method as the app: overall ratio = engine rpm / (final drive x wheel rpm),
  // nearest gear within 9 %, held for 400 ms before it's shown.
  int estimateGear(float rpm, float kmh, uint32_t now) {
    if (kmh < 8 || rpm < 900) { gear_ = 0; cand_ = 0; return 0; }
    float wheelRpm = (kmh / 3.6f) / kTyreCircM * 60.0f;
    float ratio = rpm / (kFinalDrive * wheelRpm);
    int best = 0;
    float bestErr = 0.09f;
    for (int i = 0; i < kGears; ++i) {
      float err = fabsf(ratio - kGearRatios[i]) / kGearRatios[i];
      if (err < bestErr) { bestErr = err; best = i + 1; }
    }
    if (best != cand_) { cand_ = best; candSince_ = now; }
    if (best != 0 && now - candSince_ > 400) gear_ = best;
    return gear_;
  }

  // ---------------------------------------------------------------- state
  static constexpr uint32_t SHIFT_FLASH = 0x3D7BFF;
  static constexpr uint32_t WARN_FILL = 0x7A101A;   // rgba(200,20,30,150) over the panel
  static constexpr int kMaxScale = 32;

  lv_obj_t* tile_ = nullptr;
  int32_t ledY_, ledR_, barX0_, barX1_, barTop_, barBot_, scaleY_, panTop_, panBot_, tileTop_, tileBot_;
  lv_obj_t* leds_[kLeds];
  lv_obj_t* halos_[kLeds];
  uint32_t ledCol_[kLeds], ledState_[kLeds];
  lv_obj_t* segs_[kSegs];
  uint32_t segCol_[kSegs];
  int lastSeg_ = -2;
  lv_obj_t* scale_[kMaxScale];
  int nScale_ = 0;
  int32_t rpmMax_ = 6000, redline_ = 4500, shift_ = 3800;

  lv_obj_t *speedVal_, *speedUnitLbl_, *speedFoot_, *gearVal_, *gearFoot_, *rpmVal_, *rpmFoot_;
  char speedTxt_[16] = "", speedFootTxt_[16] = "", gearTxt_[16] = "", gearFootTxt_[16] = "",
       rpmTxt_[16] = "", rpmFootTxt_[16] = "";
  const char* speedUnit_ = nullptr;
  uint32_t rpmColor_ = 0, gearColor_ = 0, footColor_ = 0, rpmZone_ = 0;
  lv_obj_t *rpmCap_ = nullptr, *rpmStrip_ = nullptr;
  float peakKmh_ = 0, peakRpm_ = 0;
  Tile tiles_[8];

  float rpm_ = 0;
  uint32_t sweepStart_ = 0, lastStatus_ = 0;
  int gear_ = 0, cand_ = 0;
  uint32_t candSince_ = 0;
};

}  // namespace

Page* page_race_create() { return new RacePage(); }
