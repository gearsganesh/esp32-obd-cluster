// Trip computer, peak-hold values and the 0-100 km/h (0-60 mph) timer.
// Fed from the UI loop with the latest channel values; platform independent.
#pragma once
#include <stdint.h>

enum class PerfState : uint8_t { WAIT_STOP, ARMED, RUNNING, DONE };

struct TripData {
  double distanceKm = 0;
  double fuelL = 0;
  uint32_t driveTimeMs = 0;   // time with engine running
  uint32_t movingTimeMs = 0;
  float avgSpeedKmh() const { return movingTimeMs > 1000 ? (float)(distanceKm / (movingTimeMs / 3600000.0)) : 0; }
  float avgEconomy() const { return distanceKm > 0.2 ? (float)(fuelL / distanceKm * 100.0) : 0; }
};

struct PeakData {
  float speed = 0, rpm = 0, boost = -1000, coolant = -1000, iat = -1000;
};

struct PerfData {
  PerfState state = PerfState::WAIT_STOP;
  float targetKmh = 100;      // 100 km/h, or 96.56 km/h for 0-60 mph
  float elapsedS = 0;         // live while RUNNING, final when DONE
  float lastS = 0;
  float bestS = 0;
  bool newBest = false;
};

void trip_update(uint32_t nowMs);   // call ~10x per second
void trip_reset();
void peaks_reset();
void perf_reset_best();

const TripData& trip();
const PeakData& peaks();
const PerfData& perf();
