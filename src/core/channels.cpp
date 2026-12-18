#include "channels.h"
#include "platform.h"
#include <math.h>

#define NA NAN

// label, qty, min, max, warnLo, warnHi, critLo, critHi, decimals
static const ChannelInfo kInfo[CH_COUNT] = {
  /* RPM        */ {"RPM",        Qty::RPM,       0, 8000, NA, NA, NA, NA, 0},
  /* SPEED      */ {"SPEED",      Qty::SPEED,     0, 200,  NA, NA, NA, NA, 0},
  /* COOLANT    */ {"COOLANT",    Qty::TEMP,     40, 120,  NA, 105, NA, 112, 0},
  /* IAT        */ {"INTAKE AIR", Qty::TEMP,      0, 80,   NA, 60, NA, 70, 0},
  /* OIL_TEMP   */ {"OIL TEMP",   Qty::TEMP,     40, 150,  NA, 125, NA, 135, 0},
  /* AMBIENT    */ {"AMBIENT",    Qty::TEMP,    -30, 50,   NA, NA, NA, NA, 0},
  /* MAP        */ {"MANIFOLD",   Qty::PRESS_ABS, 0, 200,  NA, NA, NA, NA, 0},
  /* BARO       */ {"BARO",       Qty::PRESS_ABS, 70, 110, NA, NA, NA, NA, 0},
  /* BOOST      */ {"BOOST",      Qty::PRESS_REL, -100, 150, NA, 130, NA, 145, 0},
  /* THROTTLE   */ {"THROTTLE",   Qty::PERCENT,   0, 100,  NA, NA, NA, NA, 0},
  /* LOAD       */ {"ENGINE LOAD",Qty::PERCENT,   0, 100,  NA, NA, NA, NA, 0},
  /* TIMING     */ {"TIMING ADV", Qty::DEG,     -10, 50,   NA, NA, NA, NA, 1},
  /* MAF        */ {"AIR FLOW",   Qty::FLOW_GS,   0, 80,   NA, NA, NA, NA, 0},
  /* STFT       */ {"SHORT TRIM", Qty::PERCENT, -25, 25,  -20, 20, -25, 25, 1},
  /* LTFT       */ {"LONG TRIM",  Qty::PERCENT, -25, 25,  -15, 15, -20, 20, 1},
  /* LAMBDA     */ {"LAMBDA",     Qty::RATIO,   0.6, 1.4,  NA, NA, NA, NA, 2},
  /* AFR        */ {"AIR / FUEL", Qty::RATIO,    10, 20,   NA, 16.0, NA, 17.0, 1},
  /* VOLTAGE    */ {"BATTERY",    Qty::VOLT,     10, 16, 11.8, 15.2, 11.5, 15.5, 1},
  /* FUEL_LEVEL */ {"FUEL",       Qty::PERCENT,   0, 100,  15, NA, 7, NA, 0},
  /* FUEL_RATE  */ {"FUEL RATE",  Qty::FUEL_RATE, 0, 25,   NA, NA, NA, NA, 1},
  /* ECONOMY    */ {"ECONOMY",    Qty::ECONOMY,   0, 30,   NA, NA, NA, NA, 1},
};

struct ChState {
  volatile float v;
  volatile uint32_t t;      // plat_millis() of last update, 0 = never
  volatile bool supported;
};
static ChState s_ch[CH_COUNT];

static constexpr uint32_t kStaleMs = 6000;

const ChannelInfo& ch_info(Ch c) { return kInfo[(int)c]; }

void ch_set(Ch c, float v) {
  ChState& s = s_ch[(int)c];
  s.v = v;
  uint32_t now = plat_millis();
  s.t = now ? now : 1;
}

bool ch_fresh(Ch c) {
  const ChState& s = s_ch[(int)c];
  return s.t != 0 && (plat_millis() - s.t) < kStaleMs;
}

uint32_t ch_age_ms(Ch c) {
  const ChState& s = s_ch[(int)c];
  return s.t ? plat_millis() - s.t : UINT32_MAX;
}

bool ch_get(Ch c, float* out) {
  if (!ch_fresh(c)) return false;
  *out = s_ch[(int)c].v;
  return true;
}

float ch_value(Ch c, float fallback) {
  float v;
  return ch_get(c, &v) ? v : fallback;
}

void ch_set_supported(Ch c, bool s) { s_ch[(int)c].supported = s; }
bool ch_supported(Ch c) { return s_ch[(int)c].supported; }

void ch_reset_all() {
  for (auto& s : s_ch) { s.t = 0; s.v = 0; s.supported = false; }
}

Level ch_level(Ch c, float v) {
  const ChannelInfo& i = kInfo[(int)c];
  if ((!isnan(i.critHi) && v >= i.critHi) || (!isnan(i.critLo) && v <= i.critLo)) return Level::CRIT;
  if ((!isnan(i.warnHi) && v >= i.warnHi) || (!isnan(i.warnLo) && v <= i.warnLo)) return Level::WARN;
  return Level::OK;
}

void ch_update_derived(float stoich, float displacementL, float volEff) {
  float map, baro = 101.3f, lambda, maf, rpm, iat, speed, rate;

  ch_get(Ch::BARO, &baro);
  if (ch_get(Ch::MAP, &map)) ch_set(Ch::BOOST, map - baro);

  bool haveLambda = ch_get(Ch::LAMBDA, &lambda);
  if (haveLambda) ch_set(Ch::AFR, lambda * stoich);

  // Fuel rate: use PID 0x5E when the ECU supports it, otherwise estimate it
  // from mass air flow (MAF sensor, or speed-density from MAP/IAT/RPM).
  if (!ch_supported(Ch::FUEL_RATE)) {
    bool haveAir = ch_get(Ch::MAF, &maf);
    if (!haveAir && ch_get(Ch::MAP, &map) && ch_get(Ch::RPM, &rpm)) {
      if (!ch_get(Ch::IAT, &iat)) iat = 25.0f;
      float tK = iat + 273.15f;
      maf = map * displacementL * volEff * (rpm / 120.0f) * 1000.0f / (287.05f * tK);
      haveAir = true;
    }
    if (haveAir) {
      float afr = haveLambda ? lambda * stoich : stoich;
      if (afr < 5) afr = stoich;
      const float fuelDensity = 745.0f;  // g/L, petrol
      ch_set(Ch::FUEL_RATE, maf * 3600.0f / (afr * fuelDensity));
    }
  }

  if (ch_get(Ch::FUEL_RATE, &rate) && ch_get(Ch::SPEED, &speed) && speed > 3.0f)
    ch_set(Ch::ECONOMY, rate / speed * 100.0f);
}
