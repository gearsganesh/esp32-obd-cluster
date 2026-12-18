// Vehicle data channels. Every value the cluster can show is a channel with
// metadata (label, range, thresholds). Values are stored in canonical metric
// units; conversion to the user's unit system happens only at display time.
#pragma once
#include <stdint.h>

enum class Ch : uint8_t {
  RPM, SPEED, COOLANT, IAT, OIL_TEMP, AMBIENT,
  MAP, BARO, BOOST,          // kPa abs, kPa abs, kPa relative (derived)
  THROTTLE, LOAD, TIMING, MAF,
  STFT, LTFT, LAMBDA, AFR,   // AFR derived from lambda * stoich
  VOLTAGE, FUEL_LEVEL, FUEL_RATE, ECONOMY, // L/h, L/100km (derived)
  COUNT
};
constexpr int CH_COUNT = (int)Ch::COUNT;

// Physical quantity - decides unit conversion and formatting.
enum class Qty : uint8_t {
  NONE, RPM, SPEED, TEMP, PRESS_ABS, PRESS_REL, PERCENT, DEG, FLOW_GS,
  RATIO, VOLT, FUEL_RATE, ECONOMY
};

enum class Level : uint8_t { NONE, OK, WARN, CRIT };

struct ChannelInfo {
  const char* label;   // "COOLANT"
  Qty qty;
  float min, max;      // gauge range (canonical units)
  float warnLo, warnHi, critLo, critHi;  // NAN = unused
  uint8_t decimals;    // in canonical units
};

const ChannelInfo& ch_info(Ch c);

// --- live values ---------------------------------------------------------
void  ch_set(Ch c, float v);           // also stamps time + marks supported
bool  ch_get(Ch c, float* out);        // false if never received or stale
float ch_value(Ch c, float fallback = 0.0f);
bool  ch_fresh(Ch c);
void  ch_set_supported(Ch c, bool s);
bool  ch_supported(Ch c);
void  ch_reset_all();
Level ch_level(Ch c, float v);         // threshold evaluation (canonical)
uint32_t ch_age_ms(Ch c);

// Recompute derived channels (BOOST, AFR, FUEL_RATE, ECONOMY) from inputs.
void  ch_update_derived(float stoichAfr, float displacementL, float volEff);
