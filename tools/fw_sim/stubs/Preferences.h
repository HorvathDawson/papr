#pragma once
#include "Arduino.h"
extern std::map<std::string, std::vector<uint8_t>> NVS;   // survives a simulated power cycle
struct Preferences {
  bool begin(const char*, bool) { return true; }
  bool isKey(const char* k) { return NVS.count(k); }
  void remove(const char* k) { NVS.erase(k); }
  size_t putBytes(const char* k, const void* p, size_t n) { auto b = (const uint8_t*)p; NVS[k].assign(b, b + n); return n; }
  size_t getBytes(const char* k, void* p, size_t n) { if (!isKey(k) || NVS[k].size() > n) return 0; memcpy(p, NVS[k].data(), NVS[k].size()); return NVS[k].size(); }
  template <class T> void put(const char* k, T v) { putBytes(k, &v, sizeof v); }
  template <class T> T get(const char* k, T d) { getBytes(k, &d, sizeof d); return d; }
  void putBool(const char* k, bool v) { put(k, v); }         bool getBool(const char* k, bool d) { return get<uint8_t>(k, d) == 1; }
  void putUChar(const char* k, uint8_t v) { put(k, v); }     uint8_t getUChar(const char* k, uint8_t d) { return get(k, d); }
  void putUShort(const char* k, uint16_t v) { put(k, v); }   uint16_t getUShort(const char* k, uint16_t d) { return get(k, d); }
  void putULong(const char* k, uint32_t v) { put(k, v); }    uint32_t getULong(const char* k, uint32_t d) { return get(k, d); }
  void putFloat(const char* k, float v) { put(k, v); }       float getFloat(const char* k, float d) { return get(k, d); }
};
