// ELM327 over Bluetooth Low Energy (NimBLE). ESP32 only.
//
// Finds the adapter by name / advertised service, connects, and locates the
// serial-over-GATT characteristics. Handles the common layouts:
//   FFF0 : FFF1 notify / FFF2 write        (Vgate iCar Pro BLE, Veepeak, most clones)
//   FFE0 : FFE1 notify+write               (HM-10 style clones)
//   18F0 : 2AF0 notify / 2AF1 write        (OBDLink CX, Carista)
//   any other service with one notify + one write characteristic (fallback)
// The last good adapter address is remembered in settings for fast reconnect.
#pragma once
#ifdef ARDUINO
#include "obd.h"

class NimBLEClient;
class NimBLERemoteCharacteristic;

class BleElmTransport : public ElmTransport {
public:
  bool connect() override;
  void disconnect() override;
  bool connected() override;
  bool write(const char* s, size_t n) override;
  size_t read(char* buf, size_t max) override;
  const char* name() override { return name_; }
  int rssi() override;

private:
  bool setupClient();
  bool attach();          // discover characteristics + subscribe
  void remember();

  NimBLEClient* client_ = nullptr;
  NimBLERemoteCharacteristic* rx_ = nullptr;   // notify (adapter -> us)
  NimBLERemoteCharacteristic* tx_ = nullptr;   // write  (us -> adapter)
  bool txNoResponse_ = false;
  uint8_t savedFails_ = 0;
  char name_[32] = "ELM327";
};
#endif
