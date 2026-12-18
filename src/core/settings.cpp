#include "settings.h"

Settings g_settings;

float settings_stoich() {
  switch (g_settings.fuel) {
    case FuelType::DIESEL: return 14.5f;
    case FuelType::E85:    return 9.8f;
    case FuelType::LPG:    return 15.5f;
    default:               return 14.7f;
  }
}
