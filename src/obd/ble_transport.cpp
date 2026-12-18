#ifdef ARDUINO
#include "ble_transport.h"
#include "../core/settings.h"
#include "../core/platform.h"
#include <NimBLEDevice.h>
#include <ctype.h>
#include <string.h>

// ---------------------------------------------------------------------------
// RX ring buffer filled from the NimBLE host task (notify callback).
// ---------------------------------------------------------------------------
static constexpr size_t kRxSize = 2048;
static uint8_t s_rx[kRxSize];
static volatile size_t s_head = 0, s_tail = 0;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_linkUp = false;

static void on_notify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  portENTER_CRITICAL(&s_mux);
  for (size_t i = 0; i < len; ++i) {
    size_t next = (s_head + 1) % kRxSize;
    if (next == s_tail) break;   // full: drop
    s_rx[s_head] = data[i];
    s_head = next;
  }
  portEXIT_CRITICAL(&s_mux);
}

class ClientCb : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient*) override { s_linkUp = true; }
  void onDisconnect(NimBLEClient*, int reason) override {
    s_linkUp = false;
    LOGI("BLE: disconnected (reason %d)", reason);
  }
};
static ClientCb s_cb;

// ---------------------------------------------------------------------------
struct KnownLayout { const char* svc; const char* rx; const char* tx; };
static const KnownLayout kLayouts[] = {
  {"fff0", "fff1", "fff2"},
  {"ffe0", "ffe1", "ffe1"},
  {"18f0", "2af0", "2af1"},
  {"e7810a71-73ae-499d-8c15-faa9aef0c3f2", "bef8d6c9-9c21-4c9e-b632-bd58c1009f9f", "bef8d6c9-9c21-4c9e-b632-bd58c1009f9f"},
};

static const char* kNameHints[] = {"OBD", "ELM", "VLINK", "V-LINK", "VGATE", "ICAR", "VEEPEAK", "KONNWEI",
                                   "OBDLINK", "CARISTA", "LELINK", "KIWI", "THINKCAR", "BAFX", "SCAN", "CAR"};

static int score_device(const NimBLEAdvertisedDevice* d) {
  int score = 0;
  if (d->haveName()) {
    std::string n = d->getName();
    for (auto& ch : n) ch = (char)toupper((unsigned char)ch);
    for (const char* h : kNameHints)
      if (n.find(h) != std::string::npos) { score += 10; break; }
  }
  for (const KnownLayout& l : kLayouts)
    if (d->isAdvertisingService(NimBLEUUID(l.svc))) { score += 6; break; }
  return score;
}

bool BleElmTransport::setupClient() {
  static bool inited = false;
  if (!inited) {
    NimBLEDevice::init("OBD-Cluster");
    NimBLEDevice::setPower(9);
    // "Just works" bonding: needed by OBDLink / Carista style adapters, harmless for others.
    NimBLEDevice::setSecurityAuth(true, false, true);
    inited = true;
  }
  if (!client_) {
    client_ = NimBLEDevice::createClient();
    client_->setClientCallbacks(&s_cb, false);
    client_->setConnectTimeout(6000);
    // Faster connection interval = lower request latency (7.5-15 ms).
    client_->setConnectionParams(6, 12, 0, 200);
  }
  return client_ != nullptr;
}

bool BleElmTransport::attach() {
  rx_ = tx_ = nullptr;
  for (const KnownLayout& l : kLayouts) {
    NimBLERemoteService* s = client_->getService(NimBLEUUID(l.svc));
    if (!s) continue;
    NimBLERemoteCharacteristic* r = s->getCharacteristic(NimBLEUUID(l.rx));
    NimBLERemoteCharacteristic* t = s->getCharacteristic(NimBLEUUID(l.tx));
    if (r && t && (r->canNotify() || r->canIndicate()) && (t->canWrite() || t->canWriteNoResponse())) {
      rx_ = r; tx_ = t;
      break;
    }
  }
  if (!rx_) {
    // Fallback: first non-standard service with a notify and a write characteristic.
    for (NimBLERemoteService* s : client_->getServices(true)) {
      NimBLEUUID u = s->getUUID();
      if (u.bitSize() == 16) {
        uint16_t v = *(const uint16_t*)u.getValue();
        if (v == 0x1800 || v == 0x1801 || v == 0x180A || v == 0x180F) continue;
      }
      NimBLERemoteCharacteristic *r = nullptr, *t = nullptr;
      for (NimBLERemoteCharacteristic* ch : s->getCharacteristics(true)) {
        if (!r && (ch->canNotify() || ch->canIndicate())) r = ch;
        if (!t && (ch->canWrite() || ch->canWriteNoResponse())) t = ch;
      }
      if (r && t) { rx_ = r; tx_ = t; break; }
    }
  }
  if (!rx_ || !tx_) {
    LOGI("BLE: no serial characteristics found");
    return false;
  }
  txNoResponse_ = tx_->canWriteNoResponse();
  bool ok = rx_->canNotify() ? rx_->subscribe(true, on_notify) : rx_->subscribe(false, on_notify);
  if (!ok) {
    LOGI("BLE: subscribe failed");
    return false;
  }
  s_head = s_tail = 0;
  LOGI("BLE: attached rx=%s tx=%s", rx_->getUUID().toString().c_str(), tx_->getUUID().toString().c_str());
  return true;
}

void BleElmTransport::remember() {
  std::string addr = client_->getPeerAddress().toString();
  uint8_t type = client_->getPeerAddress().getType();
  if (strcmp(addr.c_str(), g_settings.adapterAddr) || type != g_settings.adapterAddrType) {
    snprintf(g_settings.adapterAddr, sizeof(g_settings.adapterAddr), "%s", addr.c_str());
    g_settings.adapterAddrType = type;
    settings_save();
  }
}

bool BleElmTransport::connect() {
  if (!setupClient()) return false;

  // 1) Fast path: the adapter we used last time.
  if (g_settings.adapterAddr[0] && savedFails_ < 3) {
    NimBLEAddress addr(std::string(g_settings.adapterAddr), g_settings.adapterAddrType);
    LOGI("BLE: connecting to saved adapter %s", g_settings.adapterAddr);
    if (client_->connect(addr) && attach()) {
      savedFails_ = 0;
      return true;
    }
    client_->disconnect();
    savedFails_++;
    return false;      // retry the saved address a few times before scanning
  }
  savedFails_ = 0;

  // 2) Scan and pick the most likely adapter.
  LOGI("BLE: scanning...");
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  NimBLEScanResults res = scan->getResults(5000, false);

  const NimBLEAdvertisedDevice* best = nullptr;
  int bestScore = 0, bestRssi = -127;
  for (int i = 0; i < res.getCount(); ++i) {
    const NimBLEAdvertisedDevice* d = res.getDevice(i);
    int sc = score_device(d);
    if (sc > bestScore || (sc == bestScore && sc > 0 && d->getRSSI() > bestRssi)) {
      best = d; bestScore = sc; bestRssi = d->getRSSI();
    }
  }
  if (!best) {
    LOGI("BLE: no OBD adapter found (%d devices seen)", res.getCount());
    scan->clearResults();
    return false;
  }
  snprintf(name_, sizeof(name_), "%s", best->haveName() ? best->getName().c_str() : best->getAddress().toString().c_str());
  LOGI("BLE: connecting to %s (rssi %d)", name_, bestRssi);
  bool ok = client_->connect(best) && attach();
  scan->clearResults();
  if (!ok) { client_->disconnect(); return false; }
  remember();
  return true;
}

void BleElmTransport::disconnect() {
  if (client_ && client_->isConnected()) client_->disconnect();
  rx_ = tx_ = nullptr;
}

bool BleElmTransport::connected() {
  return client_ && s_linkUp && client_->isConnected() && rx_ && tx_;
}

bool BleElmTransport::write(const char* s, size_t n) {
  if (!connected()) return false;
  size_t mtu = client_->getMTU();
  size_t chunk = mtu > 23 ? mtu - 3 : 20;
  for (size_t off = 0; off < n; off += chunk) {
    size_t len = n - off < chunk ? n - off : chunk;
    if (!tx_->writeValue((const uint8_t*)s + off, len, !txNoResponse_)) return false;
  }
  return true;
}

size_t BleElmTransport::read(char* buf, size_t max) {
  size_t n = 0;
  portENTER_CRITICAL(&s_mux);
  while (s_tail != s_head && n < max) {
    buf[n++] = (char)s_rx[s_tail];
    s_tail = (s_tail + 1) % kRxSize;
  }
  portEXIT_CRITICAL(&s_mux);
  return n;
}

int BleElmTransport::rssi() {
  return connected() ? client_->getRssi() : 0;
}
#endif
