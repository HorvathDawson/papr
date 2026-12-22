#pragma once
#include "Arduino.h"
constexpr int U_FLASH = 0;
struct UpdateT {
  bool run = false;
  bool isRunning() { return run; } void abort() { run = false; } const char* errorString() { return ""; }
  bool begin(size_t, int) { return run = true; } size_t write(uint8_t*, size_t n) { return n; } bool end() { run = false; return true; }
};
inline UpdateT Update;
