// OBD-II link: talks to an ELM327 through a byte transport (BLE on the ESP32,
// or the built-in car emulator for demo mode / the PC simulator) and keeps
// the channel table up to date.
#pragma once
#include <stdint.h>
#include <stddef.h>

class ElmTransport {
public:
  virtual ~ElmTransport() {}
  virtual bool connect() = 0;              // blocking: discover + connect
  virtual void disconnect() = 0;
  virtual bool connected() = 0;
  virtual bool write(const char* s, size_t n) = 0;
  virtual size_t read(char* buf, size_t max) = 0;   // non-blocking
  virtual const char* name() = 0;          // "Vgate iCar Pro" / "Demo car"
  virtual int rssi() { return 0; }
};

enum class LinkState : uint8_t {
  IDLE, SCANNING, CONNECTING, INIT_ELM, SEARCHING_ECU, ONLINE, NO_ECU, ERROR
};

constexpr int OBD_MAX_DTC = 16;

struct ObdStatus {
  LinkState state = LinkState::IDLE;
  bool demo = false;
  char adapter[32] = "";
  char elmVersion[24] = "";
  char protocol[40] = "";
  char vin[18] = "";
  char lastError[40] = "";
  float requestsPerSec = 0;
  int rssi = 0;
  // diagnostics
  bool dtcBusy = false;
  bool dtcValid = false;
  int dtcCount = 0;
  char dtc[OBD_MAX_DTC][6] = {};
  bool dtcPending[OBD_MAX_DTC] = {};
  bool milOn = false;
};

// Starts the OBD worker (FreeRTOS task on ESP32, std::thread on PC).
void obd_start(ElmTransport* live, ElmTransport* demo);
void obd_set_demo(bool demo);

// Thread-safe copy of the link status for the UI.
void obd_get_status(ObdStatus* out);
const char* obd_state_text(LinkState s);

// Requests executed asynchronously by the worker.
void obd_request_read_dtc();
void obd_request_clear_dtc();
void obd_request_forget_adapter();

// Runs the worker loop on the calling thread (used by obd_start).
void obd_worker_loop();
