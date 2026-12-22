#pragma once
#include "Arduino.h"
namespace NIMBLE_PROPERTY { enum { READ = 1, WRITE = 2, NOTIFY = 4 }; }
struct NimBLEAddress { std::string toString() { return "phone"; } };
struct NimBLEConnInfo { NimBLEAddress getAddress() { return {}; } };
struct NimBLEAttValue { std::vector<uint8_t> v; const uint8_t* data() const { static uint8_t none; return v.empty() ? &none : v.data(); } size_t size() const { return v.size(); } };
struct NimBLECharacteristic;
struct NimBLECharacteristicCallbacks { virtual void onWrite(NimBLECharacteristic*, NimBLEConnInfo&) {} };
struct NimBLECharacteristic {
  std::vector<uint8_t> v; NimBLECharacteristicCallbacks* cb = nullptr;
  void setValue(const uint8_t* p, size_t n) { v.assign(p, p + n); }
  NimBLEAttValue getValue() { return {v}; }
  void notify() {}
  void setCallbacks(NimBLECharacteristicCallbacks* c) { cb = c; }
  void phoneWrites(std::vector<uint8_t> d) { v = d; NimBLEConnInfo i; cb->onWrite(this, i); }
};
struct NimBLEService { NimBLECharacteristic* createCharacteristic(const char*, int, int = 0) { return new NimBLECharacteristic; } };
struct NimBLEServer;
struct NimBLEServerCallbacks {
  virtual void onConnect(NimBLEServer*, NimBLEConnInfo&) {}
  virtual void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {}
};
struct NimBLEServer {
  NimBLEServerCallbacks* cb = nullptr; int n = 0;
  void setCallbacks(NimBLEServerCallbacks* c) { cb = c; }
  NimBLEService* createService(const char*) { return new NimBLEService; }
  int getConnectedCount() { return n; }
};
struct NimBLEAdvertising { void setName(const char*) {} void addServiceUUID(const char*) {} void start() {} };
struct NimBLEDevice {
  static void init(const char*) {} static void setMTU(int) {}
  static NimBLEServer* createServer() { return new NimBLEServer; }
  static NimBLEAdvertising* getAdvertising() { static NimBLEAdvertising a; return &a; }
  static void startAdvertising() {}
};
