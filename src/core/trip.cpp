#include "trip.h"
#include "channels.h"
#include "settings.h"

static TripData s_trip;
static PeakData s_peak;
static PerfData s_perf;
static uint32_t s_lastMs = 0;
static uint32_t s_stopSinceMs = 0;
static uint32_t s_runStartMs = 0;
static float s_prevSpeed = 0;
static uint32_t s_prevSpeedMs = 0;
static uint32_t s_lastSpeedSampleMs = 0;
static uint32_t s_lastPersistMs = 0;

const TripData& trip() { return s_trip; }
const PeakData& peaks() { return s_peak; }
const PerfData& perf() { return s_perf; }

void trip_reset() {
  s_trip = TripData();
  g_settings.odoTripKm = 0;
  g_settings.tripFuelL = 0;
  g_settings.tripTimeS = 0;
  settings_save();
}

void peaks_reset() { s_peak = PeakData(); }

void perf_reset_best() {
  s_perf.bestS = 0;
  g_settings.bestZeroTo100 = 0;
  settings_save();
}

static void update_perf(uint32_t now, float speed, uint32_t speedSampleMs) {
  s_perf.targetKmh = g_settings.units == UnitSystem::IMPERIAL ? 96.5606f : 100.0f;
  if (s_perf.bestS == 0) s_perf.bestS = g_settings.bestZeroTo100;

  switch (s_perf.state) {
    case PerfState::WAIT_STOP:
    case PerfState::DONE:
      if (speed < 0.5f) {
        if (!s_stopSinceMs) s_stopSinceMs = now;
        if (now - s_stopSinceMs > 800) { s_perf.state = PerfState::ARMED; s_perf.newBest = false; }
      } else {
        s_stopSinceMs = 0;
      }
      break;
    case PerfState::ARMED:
      if (speed >= 0.5f) {
        // Launch happened somewhere between the last zero sample and this one;
        // assume the midpoint to cancel out part of the polling latency.
        s_runStartMs = s_prevSpeedMs + (speedSampleMs - s_prevSpeedMs) / 2;
        s_perf.state = PerfState::RUNNING;
        s_stopSinceMs = 0;
      }
      break;
    case PerfState::RUNNING: {
      s_perf.elapsedS = (now - s_runStartMs) / 1000.0f;
      if (speed >= s_perf.targetKmh) {
        // Interpolate the exact crossing between the two last samples.
        float t = (float)speedSampleMs;
        if (speed > s_prevSpeed && s_prevSpeedMs) {
          float f = (s_perf.targetKmh - s_prevSpeed) / (speed - s_prevSpeed);
          t = s_prevSpeedMs + f * (speedSampleMs - s_prevSpeedMs);
        }
        s_perf.elapsedS = s_perf.lastS = (t - s_runStartMs) / 1000.0f;
        s_perf.state = PerfState::DONE;
        if (s_perf.bestS == 0 || s_perf.lastS < s_perf.bestS) {
          s_perf.bestS = s_perf.lastS;
          s_perf.newBest = true;
          g_settings.bestZeroTo100 = s_perf.bestS;
          settings_save();
        }
      } else if (speed < 0.5f || s_perf.elapsedS > 60.0f) {
        s_perf.state = PerfState::WAIT_STOP;   // aborted
        s_perf.elapsedS = 0;
      }
      break;
    }
  }
}

void trip_update(uint32_t now) {
  if (!s_lastMs) {
    s_lastMs = now;
    s_trip.distanceKm = g_settings.odoTripKm;
    s_trip.fuelL = g_settings.tripFuelL;
    s_trip.driveTimeMs = g_settings.tripTimeS * 1000u;
    return;
  }
  uint32_t dt = now - s_lastMs;
  s_lastMs = now;
  if (dt > 2000) dt = 2000;  // ignore pauses (e.g. reconnects)

  float rpm = 0, speed = 0, rate = 0, v;
  bool running = ch_get(Ch::RPM, &rpm) && rpm > 300;
  bool haveSpeed = ch_get(Ch::SPEED, &speed);

  if (running) s_trip.driveTimeMs += dt;
  if (haveSpeed && speed > 0.5f) {
    s_trip.movingTimeMs += dt;
    s_trip.distanceKm += speed * dt / 3600000.0;
  }
  if (running && ch_get(Ch::FUEL_RATE, &rate)) s_trip.fuelL += rate * dt / 3600000.0;

  if (haveSpeed && speed > s_peak.speed) s_peak.speed = speed;
  if (running && rpm > s_peak.rpm) s_peak.rpm = rpm;
  if (ch_get(Ch::BOOST, &v) && v > s_peak.boost) s_peak.boost = v;
  if (ch_get(Ch::COOLANT, &v) && v > s_peak.coolant) s_peak.coolant = v;
  if (ch_get(Ch::IAT, &v) && v > s_peak.iat) s_peak.iat = v;

  if (haveSpeed) {
    // Work with the actual sample time so the timer isn't quantised to the UI rate.
    uint32_t sampleMs = now - ch_age_ms(Ch::SPEED);
    if (sampleMs != s_lastSpeedSampleMs) {
      update_perf(now, speed, sampleMs);
      s_prevSpeed = speed;
      s_prevSpeedMs = sampleMs;
      s_lastSpeedSampleMs = sampleMs;
    } else if (s_perf.state == PerfState::RUNNING) {
      s_perf.elapsedS = (now - s_runStartMs) / 1000.0f;
    }
  }

  // Persist the trip once a minute so it survives ignition off (limits flash wear).
  if (now - s_lastPersistMs > 60000 && running) {
    s_lastPersistMs = now;
    g_settings.odoTripKm = (float)s_trip.distanceKm;
    g_settings.tripFuelL = (float)s_trip.fuelL;
    g_settings.tripTimeS = s_trip.driveTimeMs / 1000u;
    settings_save();
  }
}
