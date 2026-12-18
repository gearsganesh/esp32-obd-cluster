// User settings, persisted in NVS on the ESP32 (a no-op file store in the simulator).
#pragma once
#include <stdint.h>

enum class UnitSystem : uint8_t { METRIC = 0, IMPERIAL = 1 };
enum class FuelType : uint8_t { PETROL = 0, DIESEL = 1, E85 = 2, LPG = 3 };

struct Settings {
  UnitSystem units = UnitSystem::METRIC;
  bool  pressureInPsi = false;     // boost in psi even when metric
  uint16_t redlineRpm = 4500;   // Etios Liva, as set in the head-unit app
  uint16_t shiftRpm   = 3800;      // shift lights start (flash at +500)
  uint16_t rpmScaleMax = 6000;     // gauge full scale: ceil((redline+800)/1000)*1000
  uint8_t  brightness = 80;        // %
  bool  demoMode = false;          // simulated data, no adapter needed
  bool  fastPoll = true;           // ELM327 "response count" optimisation
  FuelType fuel = FuelType::PETROL;
  float displacementL = 1.2f;      // Liva petrol 1197 cc (diesel: 1.4)      // used only when the car has no MAF sensor
  float volEff = 0.85f;
  char  adapterAddr[24] = "";      // remembered BLE MAC ("" = scan)
  uint8_t adapterAddrType = 0;
  uint16_t touchCal[8] = {0};      // resistive touch calibration
  bool  touchCalValid = false;
  float bestZeroTo100 = 0;         // seconds, 0 = none
  float odoTripKm = 0;             // persisted trip A distance
  float tripFuelL = 0;
  uint32_t tripTimeS = 0;
};

extern Settings g_settings;

void settings_load();
void settings_save();
float settings_stoich();     // stoichiometric AFR for the selected fuel
