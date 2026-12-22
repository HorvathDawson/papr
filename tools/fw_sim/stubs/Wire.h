#pragma once
#include "Arduino.h"
struct WireT {   // an SDP810-500Pa at 0x25 while W.sensor is true (scale 60 per Pa)
  uint8_t a = 0, b[9]; int i = 0;
  void begin(int, int, int) {} void setTimeOut(int) {}
  void beginTransmission(uint8_t x) { a = x; } void write(uint8_t) {}
  uint8_t endTransmission() { return a == 0x25 && W.sensor ? 0 : 2; }
  static uint8_t crc(const uint8_t* d) { uint8_t c = 0xFF; for (int i = 0; i < 2; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = c & 0x80 ? (c << 1) ^ 0x31 : c << 1; } return c; }
  uint8_t requestFrom(uint8_t x, uint8_t n) {
    if (x != 0x25 || !W.sensor) return 0;
    int16_t v[3] = {(int16_t)lroundf(constrain(W.dp, -500.0f, 500.0f) * 60), (int16_t)lroundf(W.airC * 200), 60};
    for (int k = 0; k < 3; k++) { b[3 * k] = v[k] >> 8; b[3 * k + 1] = v[k] & 0xFF; b[3 * k + 2] = crc(b + 3 * k); }
    if (W.garble) b[2] ^= 0x5A;
    i = 0; return n;
  }
  int read() { return b[i++]; }
};
inline WireT Wire;
