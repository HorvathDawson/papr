// Just enough of Arduino-ESP32 to compile papr_fw.ino on a computer, with a
// clock the test moves by hand. See ../main.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>
using std::max; using std::min; using std::lroundf;

struct World {   // everything the firmware can see or touch
  uint64_t us = 0;
  uint32_t fanPwm = 0;          // compare value on GPIO12 (0 = full speed)
  bool button = false;
  bool buzzer = false; uint32_t beeps = 0;   // GPIO21, and times it went high
  float vbat = 12.0f;
  bool sensor = true;           // SDP810 plugged in
  bool garble = false;          // its next reply fails the checksum
  float airC = 20;              // °C at the sensor
  float dp = 0;                 // Pa at its ports
  std::string log;
};
extern World W;

constexpr int LOW = 0, HIGH = 1, INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2, INPUT_PULLDOWN = 3, FALLING = 2, ADC_11db = 3;
#define constrain(x, a, b) ((x) < (a) ? (a) : (x) > (b) ? (b) : (x))
inline uint32_t millis() { return (uint32_t)(W.us / 1000); }
inline uint32_t micros() { return (uint32_t)W.us; }
inline void delay(uint32_t ms) { W.us += ms * 1000ull; }
inline void pinMode(int, int) {}
inline void digitalWrite(int p, int v) { if (p == 21) { if (v && !W.buzzer) W.beeps++; W.buzzer = v; } }
inline int digitalRead(int p) { return p == 2 ? W.button : HIGH; }
inline void attachInterrupt(int, void (*)(), int) {}
inline bool ledcAttach(int, uint32_t, uint8_t) { return true; }
inline void ledcWrite(int p, uint32_t v) { if (p == 12) W.fanPwm = v; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline uint32_t analogReadMilliVolts(int) { return (uint32_t)lroundf(W.vbat * 1000 * 22 / 122); }

struct String {
  std::string s;
  String& operator+=(const char* c) { s += c; return *this; }
  String& operator=(const char* c) { s = c; return *this; }
  size_t length() const { return s.size(); }
  const char* c_str() const { return s.c_str(); }
};
struct SerialT {
  void begin(int) {} void flush() {}
  void println(const char* c) { W.log += c; W.log += '\n'; }
  void printf(const char* f, ...) { char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); W.log += b; }
};
inline SerialT Serial;

typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
#define portENTER_CRITICAL_ISR(x) (void)(x)
#define portEXIT_CRITICAL_ISR(x) (void)(x)
struct Queue { size_t sz; std::deque<std::vector<uint8_t>> q; };
typedef Queue* QueueHandle_t;
constexpr int pdTRUE = 1;
inline QueueHandle_t xQueueCreate(int, size_t s) { return new Queue{s, {}}; }
inline int xQueueSend(QueueHandle_t q, const void* p, int) { auto b = (const uint8_t*)p; q->q.emplace_back(b, b + q->sz); return 1; }
inline int xQueueReceive(QueueHandle_t q, void* p, int) { if (q->q.empty()) return 0; memcpy(p, q->q.front().data(), q->sz); q->q.pop_front(); return 1; }
