// Metric tile widget + the generic "grid of tiles" page (ENGINE, AIR/FUEL...).
#include "pages.h"
#include "../core/units.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

using namespace theme;

void fmt_duration(uint32_t ms, char* buf, size_t len) {
  uint32_t s = ms / 1000;
  if (s >= 3600) snprintf(buf, len, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  else snprintf(buf, len, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

void MetricTile::create(lv_obj_t* parent, Ch chn, int32_t w, int32_t h, bool isCard,
                        const char* shortLbl, bool alignRight) {
  ch = chn;
  card = isCard;
  right = alignRight;
  shortLabel = shortLbl;
  const ChannelInfo& info = ch_info(chn);
  if (card) {
    root = panel(parent);
  } else {
    root = lv_obj_create(parent);
    clear_frame(root);
  }
  lv_obj_set_size(root, w, h);
  int32_t pad = card ? S(7) : 0;
  int32_t inner = h - 2 * pad;
  lv_align_t top = right ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT;
  lv_align_t bottom = right ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT;

  lbl = caption(root, shortLabel ? shortLabel : info.label);
  lv_obj_set_style_text_color(lbl, c(ch_color(chn)), 0);   // sporty: caption in channel colour
  lv_obj_set_width(lbl, w - 2 * pad);
  lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_CLIP);
  if (right) lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(lbl, top, 0, 0);

  int32_t barH = card ? S(4) : S(3);
  int32_t valPx = (int32_t)(inner * (card ? 0.46f : 0.50f));
  if (!card && valPx > (int32_t)(w * 0.55f)) valPx = (int32_t)(w * 0.55f);
  if (card && valPx > (int32_t)((w - 2 * pad) * 0.42f)) valPx = (int32_t)((w - 2 * pad) * 0.42f);
  const lv_font_t* vf = num_px(valPx);
  val = label(root, vf, TEXT, "--");
  lv_obj_align(val, bottom, 0, -(barH + S(card ? 3 : 2)) + (int32_t)(lv_font_get_line_height(vf) * 0.12f));

  unit = label(root, text_px(imax(valPx * 2 / 5, S(10))), TEXT_DIM, "");
  if (!card) lv_obj_add_flag(unit, LV_OBJ_FLAG_HIDDEN);

  bar = lv_bar_create(root);
  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, w - 2 * pad, barH);
  lv_obj_align(bar, bottom, 0, 0);
  lv_obj_set_style_bg_color(bar, c(LINE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, barH, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bar, c(ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, barH, LV_PART_INDICATOR);
  lv_bar_set_range(bar, (int32_t)(info.min * 100), (int32_t)(info.max * 100));
  if (info.min < 0) lv_bar_set_mode(bar, LV_BAR_MODE_SYMMETRICAL);
  lv_bar_set_value(bar, (int32_t)(info.min * 100), LV_ANIM_OFF);
}

void MetricTile::placeUnit() {
  if (!card) return;
  lv_obj_align_to(unit, val, LV_ALIGN_OUT_RIGHT_BOTTOM, S(3),
                  -lv_font_get_line_height(lv_obj_get_style_text_font(val, LV_PART_MAIN)) / 7);
}

void MetricTile::update() {
  char buf[16];
  bool ok;
  const char* u = units_format(ch, buf, sizeof(buf), &ok);
  float v = ch_value(ch, ch_info(ch).min);
  Level lvl = ok ? ch_level(ch, v) : Level::NONE;
  uint32_t col = ok ? level_color(lvl) : TEXT_FAINT;

  if (strcmp(buf, last)) {
    strcpy(last, buf);
    lv_label_set_text(val, buf);
    placeUnit();
    lv_bar_set_value(bar, (int32_t)(v * 100), LV_ANIM_OFF);
  }
  if (u != lastUnit) {
    lastUnit = u;
    if (card) {
      lv_label_set_text(unit, u);
      placeUnit();
    } else {
      char cap[32];
      const char* name = shortLabel ? shortLabel : ch_info(ch).label;
      if (!u[0] || !strcasecmp(name, u)) snprintf(cap, sizeof(cap), "%s", name);
      else snprintf(cap, sizeof(cap), "%s  %s", name, u);
      lv_label_set_text(lbl, cap);
    }
  }
  uint32_t barCol = !ok ? TEXT_FAINT : lvl == Level::CRIT ? CRIT : lvl == Level::WARN ? WARN : ch_value_color(ch, v);
  if (col != lastColor || barCol != lastBarColor) {
    lastColor = col;
    lastBarColor = barCol;
    lv_obj_set_style_text_color(val, c(col), 0);
    lv_obj_set_style_bg_color(bar, c(barCol), LV_PART_INDICATOR);
    if (card) lv_obj_set_style_border_color(root, c(lvl == Level::CRIT ? CRIT : lvl == Level::WARN ? WARN : LINE), 0);
  }
}

// ---------------------------------------------------------------------------
void grid_layout(int n, int32_t top, int32_t bottom, int32_t* xs, int32_t* ys, int32_t* w, int32_t* h) {
  int32_t areaX = L.safeX, areaY = L.safeY + top, areaW = L.safeW, areaH = L.safeH - top - bottom;
  int cols = areaW >= areaH ? 3 : 2;
  if (L.round) {
    // Two columns in a portrait rectangle inscribed in the circle uses the
    // round glass better than a 3x2 grid in the inner square.
    cols = 2;
    int32_t hw = (int32_t)(L.r * 0.62f), hh = (int32_t)(L.r * 0.74f);
    areaX = L.cx - hw; areaW = 2 * hw;
    areaY = L.cy - hh + top; areaH = 2 * hh - top - bottom;
  }
  int rows = (n + cols - 1) / cols;
  int32_t gap = S(6);
  int32_t m = L.round ? 0 : S(6);
  areaX += m; areaW -= 2 * m;
  if (top == 0) { areaY += m; areaH -= m; }
  if (bottom == 0) areaH -= m;
  int32_t tw = (areaW - gap * (cols - 1)) / cols;
  int32_t th = (areaH - gap * (rows - 1)) / rows;
  int32_t totalW = tw * cols + gap * (cols - 1), totalH = th * rows + gap * (rows - 1);
  int32_t x0 = areaX + (areaW - totalW) / 2, y0 = areaY + (areaH - totalH) / 2;
  for (int i = 0; i < n; ++i) {
    xs[i] = x0 + (i % cols) * (tw + gap);
    ys[i] = y0 + (i / cols) * (th + gap);
  }
  *w = tw; *h = th;
}

void StatCell::create(lv_obj_t* parent, const char* cap, int32_t w, int32_t h) {
  root = panel(parent);
  lv_obj_set_size(root, w, h);
  int32_t inner = h - 2 * S(7);
  lv_obj_t* l = caption(root, cap);
  lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, 0);
  int32_t px = (int32_t)(inner * 0.50f);
  if (px > (int32_t)(w * 0.30f)) px = (int32_t)(w * 0.30f);
  val = label(root, num_px(px), TEXT, "--");
  lv_obj_align(val, LV_ALIGN_BOTTOM_LEFT, 0, (int32_t)(lv_font_get_line_height(num_px(px)) * 0.12f));
  unit = label(root, text_px(imax(px * 2 / 5, S(10))), TEXT_DIM, "");
}

void StatCell::set(const char* v, const char* u, uint32_t color) {
  bool moved = false;
  if (strcmp(v, last)) { snprintf(last, sizeof(last), "%s", v); lv_label_set_text(val, v); moved = true; }
  if (u != lastUnit) { lastUnit = u; lv_label_set_text(unit, u); moved = true; }
  lv_obj_set_style_text_color(val, c(color), 0);
  if (moved) lv_obj_align_to(unit, val, LV_ALIGN_OUT_RIGHT_BOTTOM, S(3), -lv_font_get_line_height(lv_obj_get_style_text_font(val, LV_PART_MAIN)) / 7);
}

// ---------------------------------------------------------------------------
class GaugesPage : public Page {
public:
  GaugesPage(const char* t, const Ch* ch, int n) : title_(t), n_(n > 6 ? 6 : n) {
    for (int i = 0; i < n_; ++i) ch_[i] = ch[i];
  }
  const char* title() const override { return title_; }

  void create(lv_obj_t* tile) override {
    int32_t x[6], y[6], w, h;
    grid_layout(n_, 0, 0, x, y, &w, &h);
    for (int i = 0; i < n_; ++i) {
      tiles_[i].create(tile, ch_[i], w, h, true);
      lv_obj_set_pos(tiles_[i].root, x[i], y[i]);
    }
  }

  void update(uint32_t) override {
    for (int i = 0; i < n_; ++i) tiles_[i].update();
  }

private:
  const char* title_;
  int n_;
  Ch ch_[6];
  MetricTile tiles_[6];
};

Page* page_gauges_create(const char* title, const Ch* channels, int count) {
  return new GaugesPage(title, channels, count);
}
