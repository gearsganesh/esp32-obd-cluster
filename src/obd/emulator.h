// A software ELM327 connected to a simple vehicle model (turbo petrol, 6-speed).
// Used for demo mode on the device and for the PC simulator. It speaks the same
// text protocol as a real adapter, so the full OBD pipeline is exercised.
#pragma once
#include "obd.h"

class EmulatedElm : public ElmTransport {
public:
  bool connect() override;
  void disconnect() override { connected_ = false; }
  bool connected() override { return connected_; }
  bool write(const char* s, size_t n) override;
  size_t read(char* buf, size_t max) override;
  const char* name() override { return "Demo car (emulated ELM327)"; }
  int rssi() override { return -48; }

private:
  void process(const char* cmd);
  void respond(const char* s);
  void respondBytes(const uint8_t* b, int n);
  bool pidData(uint8_t pid, uint8_t* out, int* n);
  void stepModel();

  bool connected_ = false;
  bool spaces_ = true;
  bool dtcCleared_ = false;
  char in_[64];
  int inLen_ = 0;
  char out_[512];
  int outLen_ = 0, outPos_ = 0;
  uint32_t readyAt_ = 0;

  // vehicle model
  uint32_t lastStep_ = 0;
  float t_ = 0;          // seconds since start
  float v_ = 0;          // m/s
  float rpm_ = 850;
  int gear_ = 1;
  float throttle_ = 0, brake_ = 0;
  float boost_ = 0;      // bar
  float coolant_ = 46, oil_ = 40;
  float lambda_ = 1.0f;
  float fuel_ = 63;
  float noise_ = 0;
};
