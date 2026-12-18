#include "units.h"
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static bool imperial() { return g_settings.units == UnitSystem::IMPERIAL; }
static bool psi() { return imperial() || g_settings.pressureInPsi; }

DisplayValue units_convert(Qty q, float v, uint8_t dec) {
  switch (q) {
    case Qty::SPEED:     return imperial() ? DisplayValue{v * 0.621371f, "mph", 0} : DisplayValue{v, "km/h", 0};
    case Qty::TEMP:      return imperial() ? DisplayValue{v * 1.8f + 32.0f, "\xC2\xB0" "F", 0} : DisplayValue{v, "\xC2\xB0" "C", 0};
    case Qty::PRESS_REL: return psi() ? DisplayValue{v * 0.145038f, "psi", 1} : DisplayValue{v / 100.0f, "bar", 2};
    case Qty::PRESS_ABS: return psi() ? DisplayValue{v * 0.145038f, "psi", 1} : DisplayValue{v, "kPa", 0};
    case Qty::FUEL_RATE: return imperial() ? DisplayValue{v / 3.78541f, "gal/h", 2} : DisplayValue{v, "L/h", 1};
    case Qty::ECONOMY:
      if (imperial()) return DisplayValue{v > 0.1f ? 235.215f / v : 0.0f, "mpg", 1};
      return DisplayValue{v, "L/100", 1};
    case Qty::RPM:       return {v, "rpm", 0};
    case Qty::PERCENT:   return {v, "%", dec};
    case Qty::DEG:       return {v, "\xC2\xB0", dec};
    case Qty::FLOW_GS:   return {v, "g/s", dec};
    case Qty::VOLT:      return {v, "V", dec};
    case Qty::RATIO:     return {v, "", dec};
    default:             return {v, "", dec};
  }
}

DisplayValue units_convert(Ch c, float v) {
  const ChannelInfo& i = ch_info(c);
  if (c == Ch::AFR) {
    // Show AFR for petrol/E85/LPG, lambda is clearer for diesel.
    if (g_settings.fuel == FuelType::DIESEL) return {v / settings_stoich(), "lambda", 2};
    return {v, "AFR", 1};
  }
  return units_convert(i.qty, v, i.decimals);
}

void units_format_value(float v, uint8_t decimals, char* buf, size_t len) {
  if (decimals == 0) snprintf(buf, len, "%d", (int)lroundf(v));
  else snprintf(buf, len, "%.*f", decimals, v);
  if (buf[0] == '-' && atof(buf) == 0.0) {  // avoid "-0.0"
    for (char* p = buf; *p; ++p) *p = p[1];
  }
}

const char* units_format(Ch c, char* buf, size_t len, bool* valid) {
  float v;
  bool ok = ch_get(c, &v);
  if (valid) *valid = ok;
  DisplayValue d = units_convert(c, ok ? v : 0.0f);
  if (!ok) snprintf(buf, len, "--");
  else units_format_value(d.v, d.decimals, buf, len);
  return d.unit;
}

const char* units_speed() { return imperial() ? "mph" : "km/h"; }
float units_speed_from_kmh(float kmh) { return imperial() ? kmh * 0.621371f : kmh; }
const char* units_distance() { return imperial() ? "mi" : "km"; }
float units_distance_from_km(float km) { return imperial() ? km * 0.621371f : km; }
const char* units_volume() { return imperial() ? "gal" : "L"; }
float units_volume_from_l(float l) { return imperial() ? l / 3.78541f : l; }
