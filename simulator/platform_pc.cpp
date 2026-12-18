// Desktop implementation of the platform layer (simulator / tests).
#include "core/platform.h"
#include "core/settings.h"
#include <chrono>
#include <thread>
#include <mutex>
#include <cstdarg>
#include <cstdio>

static const auto s_start = std::chrono::steady_clock::now();

uint32_t plat_millis() {
  using namespace std::chrono;
  return (uint32_t)duration_cast<milliseconds>(steady_clock::now() - s_start).count() + 1;
}

void plat_delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

void plat_log(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
}

PlatMutex::PlatMutex() : h_(new std::mutex()) {}
void PlatMutex::lock() { static_cast<std::mutex*>(h_)->lock(); }
void PlatMutex::unlock() { static_cast<std::mutex*>(h_)->unlock(); }

void plat_start_task(const char*, void (*fn)(), uint32_t, int) {
  std::thread(fn).detach();
}

// Settings live in memory only in the simulator.
void settings_load() {}
void settings_save() {}
