// ESP32 (Arduino + FreeRTOS) implementation of the platform layer and settings storage.
#ifdef ARDUINO
#include "../core/platform.h"
#include "../core/settings.h"
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdarg.h>

uint32_t plat_millis() { return millis(); }
void plat_delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms ? ms : 1)); }

void plat_log(const char* fmt, ...) {
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.println(buf);
}

PlatMutex::PlatMutex() : h_(xSemaphoreCreateMutex()) {}
void PlatMutex::lock() { xSemaphoreTake((SemaphoreHandle_t)h_, portMAX_DELAY); }
void PlatMutex::unlock() { xSemaphoreGive((SemaphoreHandle_t)h_); }

static void task_trampoline(void* arg) {
  ((void (*)())arg)();
  vTaskDelete(nullptr);
}

void plat_start_task(const char* name, void (*fn)(), uint32_t stackBytes, int priority) {
  // Core 0 runs the BLE host + OBD polling, core 1 (Arduino loop) runs the UI.
  xTaskCreatePinnedToCore(task_trampoline, name, stackBytes, (void*)fn, priority, nullptr, 0);
}

// Settings are stored as one versioned blob. Bump kVersion when Settings changes layout.
static constexpr uint32_t kVersion = 3;
static PlatMutex* s_nvsLock = nullptr;

void settings_load() {
  if (!s_nvsLock) s_nvsLock = new PlatMutex();
  Preferences p;
  p.begin("cluster", true);
  if (p.getUInt("ver", 0) == kVersion && p.getBytesLength("cfg") == sizeof(Settings))
    p.getBytes("cfg", &g_settings, sizeof(Settings));
  p.end();
}

void settings_save() {
  if (!s_nvsLock) s_nvsLock = new PlatMutex();
  PlatLock l(*s_nvsLock);
  Preferences p;
  p.begin("cluster", false);
  p.putBytes("cfg", &g_settings, sizeof(Settings));
  p.putUInt("ver", kVersion);
  p.end();
}
#endif
