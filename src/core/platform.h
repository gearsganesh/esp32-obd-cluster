// Thin platform layer so the core, OBD and UI code builds both on the ESP32
// (Arduino + FreeRTOS) and on a desktop PC (simulator / unit tests).
#pragma once
#include <stdint.h>
#include <stddef.h>

uint32_t plat_millis();
void plat_delay(uint32_t ms);
void plat_log(const char* fmt, ...);

#define LOGI(...) plat_log(__VA_ARGS__)

// Small mutex used to share strings / lists between the OBD task and the UI.
// Plain float channel values are written atomically and need no lock.
class PlatMutex {
public:
  PlatMutex();
  void lock();
  void unlock();
private:
  void* h_;
};

class PlatLock {
public:
  explicit PlatLock(PlatMutex& m) : m_(m) { m_.lock(); }
  ~PlatLock() { m_.unlock(); }
private:
  PlatMutex& m_;
};

// Runs fn forever on a background worker (FreeRTOS task pinned to the
// protocol core on ESP32, std::thread on PC).
void plat_start_task(const char* name, void (*fn)(), uint32_t stackBytes, int priority);
