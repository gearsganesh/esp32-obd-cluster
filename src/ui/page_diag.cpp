// Diagnostics: read / clear trouble codes, adapter + vehicle info.
#include "pages.h"
#include "../obd/obd.h"
#include "../core/platform.h"
#include <stdio.h>
#include <string.h>

using namespace theme;

struct DtcText { const char* code; const char* text; };
static const DtcText kDtcText[] = {
  {"P0010", "Cam timing actuator circuit"}, {"P0011", "Cam timing over-advanced"},
  {"P0087", "Fuel rail pressure too low"},  {"P0101", "MAF sensor range / performance"},
  {"P0106", "MAP sensor range / performance"}, {"P0113", "Intake air temp sensor high"},
  {"P0117", "Coolant temp sensor low"},     {"P0118", "Coolant temp sensor high"},
  {"P0128", "Thermostat below regulating temp"}, {"P0133", "O2 sensor slow response B1S1"},
  {"P0171", "System too lean, bank 1"},     {"P0172", "System too rich, bank 1"},
  {"P0174", "System too lean, bank 2"},     {"P0234", "Turbo overboost condition"},
  {"P0299", "Turbo underboost"},            {"P0300", "Random / multiple misfire"},
  {"P0301", "Cylinder 1 misfire"}, {"P0302", "Cylinder 2 misfire"}, {"P0303", "Cylinder 3 misfire"},
  {"P0304", "Cylinder 4 misfire"}, {"P0305", "Cylinder 5 misfire"}, {"P0306", "Cylinder 6 misfire"},
  {"P0335", "Crankshaft position sensor"},  {"P0340", "Camshaft position sensor"},
  {"P0401", "EGR flow insufficient"},       {"P0420", "Catalyst efficiency below threshold B1"},
  {"P0430", "Catalyst efficiency below threshold B2"}, {"P0442", "EVAP small leak"},
  {"P0455", "EVAP large leak"},             {"P0456", "EVAP very small leak"},
  {"P0500", "Vehicle speed sensor"},        {"P0505", "Idle air control system"},
  {"P0562", "System voltage low"},          {"P0606", "ECM processor fault"},
  {"P0700", "Transmission control system"}, {"U0100", "Lost communication with ECM"},
};

static const char* dtc_text(const char* code) {
  for (const DtcText& d : kDtcText) if (!strcmp(d.code, code)) return d.text;
  switch (code[0]) {
    case 'P': return code[1] == '0' ? "Powertrain (generic)" : "Powertrain (manufacturer)";
    case 'C': return "Chassis";
    case 'B': return "Body";
    default:  return "Network";
  }
}

class DiagPage : public Page {
public:
  const char* title() const override { return "DIAGNOSTICS"; }

  void create(lv_obj_t* tile) override {
    int32_t m = L.round ? 0 : S(6);
    lv_obj_t* col = lv_obj_create(tile);
    clear_frame(col);
    lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(col, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(col, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_pos(col, L.safeX + m, L.safeY + m);
    lv_obj_set_size(col, L.safeW - 2 * m, L.safeH - 2 * m);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(col, S(6), 0);

    lv_obj_t* row = lv_obj_create(col);
    clear_frame(row);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, S(6), 0);
    readBtn_ = button(row, LV_SYMBOL_REFRESH "  READ CODES", ACCENT);
    lv_obj_set_flex_grow(readBtn_, 1);
    lv_obj_add_event_cb(readBtn_, [](lv_event_t*) { obd_request_read_dtc(); }, LV_EVENT_CLICKED, nullptr);
    clearBtn_ = button(row, LV_SYMBOL_TRASH "  CLEAR", WARN);
    lv_obj_set_flex_grow(clearBtn_, 1);
    lv_obj_add_event_cb(clearBtn_, onClear, LV_EVENT_CLICKED, this);

    codes_ = panel(col);
    lv_obj_set_size(codes_, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(codes_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(codes_, S(4), 0);
    summary_ = label(codes_, text(14), TEXT_DIM, "Tap READ CODES to scan the ECU");
    for (int i = 0; i < OBD_MAX_DTC; ++i) {
      lv_obj_t* r = lv_obj_create(codes_);
      clear_frame(r);
      lv_obj_set_size(r, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(r, S(6), 0);
      dtcCode_[i] = label(r, text(17), WARN, "");
      dtcDesc_[i] = label(r, text(13), TEXT_DIM, "");
      lv_obj_set_flex_grow(dtcDesc_[i], 1);
      lv_label_set_long_mode(dtcDesc_[i], LV_LABEL_LONG_MODE_DOTS);
      rows_[i] = r;
      lv_obj_add_flag(r, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_t* info = panel(col);
    lv_obj_set_size(info, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(info, S(3), 0);
    caption(info, "VEHICLE & ADAPTER");
    info_ = label(info, text(13), TEXT, "");
    lv_obj_set_style_text_line_space(info_, S(2), 0);
  }

  void update(uint32_t now) override {
    if (now - last_ < 300) return;
    last_ = now;
    ObdStatus st;
    obd_get_status(&st);

    if (confirmUntil_ && now > confirmUntil_) {
      confirmUntil_ = 0;
      lv_label_set_text(lv_obj_get_child(clearBtn_, 0), LV_SYMBOL_TRASH "  CLEAR");
    }

    char buf[96];
    if (st.dtcBusy) {
      lv_label_set_text(summary_, "Reading...");
    } else if (st.dtcValid) {
      int pending = 0;
      for (int i = 0; i < st.dtcCount; ++i) pending += st.dtcPending[i];
      if (st.dtcCount == 0) snprintf(buf, sizeof(buf), LV_SYMBOL_OK "  No trouble codes   |   MIL %s", st.milOn ? "ON" : "OFF");
      else snprintf(buf, sizeof(buf), "%d stored, %d pending   |   MIL %s", st.dtcCount - pending, pending, st.milOn ? "ON" : "OFF");
      lv_label_set_text(summary_, buf);
      lv_obj_set_style_text_color(summary_, c(st.dtcCount ? (st.milOn ? CRIT : WARN) : OK), 0);
    }
    for (int i = 0; i < OBD_MAX_DTC; ++i) {
      bool show = st.dtcValid && i < st.dtcCount;
      if (!show) { lv_obj_add_flag(rows_[i], LV_OBJ_FLAG_HIDDEN); continue; }
      lv_obj_remove_flag(rows_[i], LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(dtcCode_[i], st.dtc[i]);
      lv_obj_set_style_text_color(dtcCode_[i], c(st.dtcPending[i] ? WARN : CRIT), 0);
      snprintf(buf, sizeof(buf), "%s%s", dtc_text(st.dtc[i]), st.dtcPending[i] ? "  (pending)" : "");
      lv_label_set_text(dtcDesc_[i], buf);
    }

    char rate[16];
    snprintf(rate, sizeof(rate), "%.1f req/s", st.requestsPerSec);
    snprintf(infoTxt_, sizeof(infoTxt_),
             "Link:  %s%s\nAdapter:  %s\nChip:  %s\nProtocol:  %s\nVIN:  %s\nPolling:  %s",
             obd_state_text(st.state), "",
             st.adapter[0] ? st.adapter : "-", st.elmVersion[0] ? st.elmVersion : "-",
             st.protocol[0] ? st.protocol : "-", st.vin[0] ? st.vin : "-", rate);
    lv_label_set_text(info_, infoTxt_);
  }

private:
  static void onClear(lv_event_t* e) {
    DiagPage* self = (DiagPage*)lv_event_get_user_data(e);
    if (!self->confirmUntil_) {
      self->confirmUntil_ = plat_millis() + 3000;
      lv_label_set_text(lv_obj_get_child(self->clearBtn_, 0), "TAP TO CONFIRM");
      return;
    }
    self->confirmUntil_ = 0;
    lv_label_set_text(lv_obj_get_child(self->clearBtn_, 0), LV_SYMBOL_TRASH "  CLEAR");
    obd_request_clear_dtc();
  }

  lv_obj_t *readBtn_ = nullptr, *clearBtn_ = nullptr, *codes_ = nullptr, *summary_ = nullptr, *info_ = nullptr;
  lv_obj_t* rows_[OBD_MAX_DTC] = {};
  lv_obj_t* dtcCode_[OBD_MAX_DTC] = {};
  lv_obj_t* dtcDesc_[OBD_MAX_DTC] = {};
  char infoTxt_[256] = "";
  uint32_t last_ = 0, confirmUntil_ = 0;
};

Page* page_diag_create() { return new DiagPage(); }
