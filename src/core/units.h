// Converts canonical channel values into the user's display units.
#pragma once
#include "channels.h"
#include <stddef.h>

struct DisplayValue {
  float v;
  const char* unit;   // "km/h", "°C", ...
  uint8_t decimals;
};

DisplayValue units_convert(Qty q, float canonical, uint8_t canonicalDecimals);
DisplayValue units_convert(Ch c, float canonical);

// Formats a channel value into buf ("--" when not available). Returns unit string.
const char* units_format(Ch c, char* buf, size_t len, bool* valid = nullptr);
void units_format_value(float v, uint8_t decimals, char* buf, size_t len);

const char* units_speed();       // "km/h" | "mph"
float units_speed_from_kmh(float kmh);
const char* units_distance();    // "km" | "mi"
float units_distance_from_km(float km);
const char* units_volume();      // "L" | "gal"
float units_volume_from_l(float l);
