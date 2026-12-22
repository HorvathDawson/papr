// =====================================================================
//  panel.h  —  what the unit's screen and ring light show
//
//  One place decides both, from the unit's state:
//   * panelRing(): ring light colour(s) and pattern
//   * panelDraw(): the 128x64 OLED picture, 1 bit per pixel
//  The firmware sends both to the phone app (panel / screen
//  characteristics), so the app always shows what the unit shows.
//  site/app/panel.js is a line-for-line copy used by the app's demo;
//  tools/panel_check compares the two pixel for pixel in CI.
//
//  Plain C++, no Arduino headers, so it also builds on a PC for that check.
//  Font: the 5x7 "glcdfont" from Adafruit GFX (BSD licence, Adafruit
//  Industries), characters 32-126.
// =====================================================================
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

static const uint8_t PANEL_FONT[475] = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5F, 0x00, 0x00, 0x00, 0x07, 0x00, 0x07, 0x00,
  0x14, 0x7F, 0x14, 0x7F, 0x14, 0x24, 0x2A, 0x7F, 0x2A, 0x12, 0x23, 0x13, 0x08, 0x64, 0x62,
  0x36, 0x49, 0x56, 0x20, 0x50, 0x00, 0x08, 0x07, 0x03, 0x00, 0x00, 0x1C, 0x22, 0x41, 0x00,
  0x00, 0x41, 0x22, 0x1C, 0x00, 0x2A, 0x1C, 0x7F, 0x1C, 0x2A, 0x08, 0x08, 0x3E, 0x08, 0x08,
  0x00, 0x80, 0x70, 0x30, 0x00, 0x08, 0x08, 0x08, 0x08, 0x08, 0x00, 0x00, 0x60, 0x60, 0x00,
  0x20, 0x10, 0x08, 0x04, 0x02, 0x3E, 0x51, 0x49, 0x45, 0x3E, 0x00, 0x42, 0x7F, 0x40, 0x00,
  0x72, 0x49, 0x49, 0x49, 0x46, 0x21, 0x41, 0x49, 0x4D, 0x33, 0x18, 0x14, 0x12, 0x7F, 0x10,
  0x27, 0x45, 0x45, 0x45, 0x39, 0x3C, 0x4A, 0x49, 0x49, 0x31, 0x41, 0x21, 0x11, 0x09, 0x07,
  0x36, 0x49, 0x49, 0x49, 0x36, 0x46, 0x49, 0x49, 0x29, 0x1E, 0x00, 0x00, 0x14, 0x00, 0x00,
  0x00, 0x40, 0x34, 0x00, 0x00, 0x00, 0x08, 0x14, 0x22, 0x41, 0x14, 0x14, 0x14, 0x14, 0x14,
  0x00, 0x41, 0x22, 0x14, 0x08, 0x02, 0x01, 0x59, 0x09, 0x06, 0x3E, 0x41, 0x5D, 0x59, 0x4E,
  0x7C, 0x12, 0x11, 0x12, 0x7C, 0x7F, 0x49, 0x49, 0x49, 0x36, 0x3E, 0x41, 0x41, 0x41, 0x22,
  0x7F, 0x41, 0x41, 0x41, 0x3E, 0x7F, 0x49, 0x49, 0x49, 0x41, 0x7F, 0x09, 0x09, 0x09, 0x01,
  0x3E, 0x41, 0x41, 0x51, 0x73, 0x7F, 0x08, 0x08, 0x08, 0x7F, 0x00, 0x41, 0x7F, 0x41, 0x00,
  0x20, 0x40, 0x41, 0x3F, 0x01, 0x7F, 0x08, 0x14, 0x22, 0x41, 0x7F, 0x40, 0x40, 0x40, 0x40,
  0x7F, 0x02, 0x1C, 0x02, 0x7F, 0x7F, 0x04, 0x08, 0x10, 0x7F, 0x3E, 0x41, 0x41, 0x41, 0x3E,
  0x7F, 0x09, 0x09, 0x09, 0x06, 0x3E, 0x41, 0x51, 0x21, 0x5E, 0x7F, 0x09, 0x19, 0x29, 0x46,
  0x26, 0x49, 0x49, 0x49, 0x32, 0x03, 0x01, 0x7F, 0x01, 0x03, 0x3F, 0x40, 0x40, 0x40, 0x3F,
  0x1F, 0x20, 0x40, 0x20, 0x1F, 0x3F, 0x40, 0x38, 0x40, 0x3F, 0x63, 0x14, 0x08, 0x14, 0x63,
  0x03, 0x04, 0x78, 0x04, 0x03, 0x61, 0x59, 0x49, 0x4D, 0x43, 0x00, 0x7F, 0x41, 0x41, 0x41,
  0x02, 0x04, 0x08, 0x10, 0x20, 0x00, 0x41, 0x41, 0x41, 0x7F, 0x04, 0x02, 0x01, 0x02, 0x04,
  0x40, 0x40, 0x40, 0x40, 0x40, 0x00, 0x03, 0x07, 0x08, 0x00, 0x20, 0x54, 0x54, 0x78, 0x40,
  0x7F, 0x28, 0x44, 0x44, 0x38, 0x38, 0x44, 0x44, 0x44, 0x28, 0x38, 0x44, 0x44, 0x28, 0x7F,
  0x38, 0x54, 0x54, 0x54, 0x18, 0x00, 0x08, 0x7E, 0x09, 0x02, 0x18, 0xA4, 0xA4, 0x9C, 0x78,
  0x7F, 0x08, 0x04, 0x04, 0x78, 0x00, 0x44, 0x7D, 0x40, 0x00, 0x20, 0x40, 0x40, 0x3D, 0x00,
  0x7F, 0x10, 0x28, 0x44, 0x00, 0x00, 0x41, 0x7F, 0x40, 0x00, 0x7C, 0x04, 0x78, 0x04, 0x78,
  0x7C, 0x08, 0x04, 0x04, 0x78, 0x38, 0x44, 0x44, 0x44, 0x38, 0xFC, 0x18, 0x24, 0x24, 0x18,
  0x18, 0x24, 0x24, 0x18, 0xFC, 0x7C, 0x08, 0x04, 0x04, 0x08, 0x48, 0x54, 0x54, 0x54, 0x24,
  0x04, 0x04, 0x3F, 0x44, 0x24, 0x3C, 0x40, 0x40, 0x20, 0x7C, 0x1C, 0x20, 0x40, 0x20, 0x1C,
  0x3C, 0x40, 0x30, 0x40, 0x3C, 0x44, 0x28, 0x10, 0x28, 0x44, 0x4C, 0x90, 0x90, 0x90, 0x7C,
  0x44, 0x64, 0x54, 0x4C, 0x44, 0x00, 0x08, 0x36, 0x41, 0x00, 0x00, 0x00, 0x77, 0x00, 0x00,
  0x00, 0x41, 0x36, 0x08, 0x00, 0x02, 0x01, 0x02, 0x04, 0x02,
};

constexpr int PANEL_W = 128, PANEL_H = 64, PANEL_FB = PANEL_W * PANEL_H / 8;   // 1024 bytes

// Everything the screen and ring depend on.
struct PanelState {
  uint8_t  level;        // 1..5, 6 = Max, 0 = manual
  bool     booting;      // full fan for the first 2 s
  uint8_t  duty;         // %
  uint16_t rpm;
  uint16_t vbatMv;
  uint16_t battCritMv;
  uint8_t  alarms;       // live alarm bits
  uint8_t  mode;         // 0 run, 1-3 calibration, 4 bench
  bool     bench;        // bench-only firmware
  bool     hasDp;        // pressure sensor answering
  int16_t  dpPa10;       // Δp Pa×10
  int8_t   tempC;        // -128 = none
  uint8_t  muteS;        // seconds of mute left, 0 = not muted
  uint8_t  msg;          // 0 none, 1 "FILTERS RESET"
  uint16_t flowL;        // L/min (estimated from Δp until Stage 5), 0xFFFF = none
  bool     calK;         // flow K comes from a bag calibration (no "est" label)
  uint16_t runtimeMin;   // minutes of battery left, 0xFFFF = unknown (volts shown instead)
};

// Alarms that sound and blink (everything but the "muted" bit), most urgent first.
static const uint8_t PANEL_AL_ORDER[7] = {4, 7, 5, 0, 1, 3, 2};
static const char* const PANEL_AL_TEXT[8] = {
  "LOW FLOW", "FAN MAXED", "FILTERS SOON", "BATTERY LOW",
  "BATTERY CRITICAL", "SENSOR FAULT", "MUTED", "FAN STALLED"};

// ---------- ring light ----------
// pattern 0: solid a · 1: blink a / off, 2 Hz · 2: alternate a / b, 1 Hz
struct PanelRing { uint8_t a[3], b[3], pattern; };
static const uint8_t PANEL_LEVEL_RGB[7][3] = {
  {160, 0, 255},                                   // 0 manual: purple
  {0, 90, 255}, {0, 200, 200}, {0, 220, 60},       // levels 1-3: blue, cyan, green
  {255, 190, 0}, {255, 90, 0},                     // levels 4-5: yellow, orange
  {255, 255, 255}};                                // Max: white
static const uint8_t PANEL_RED[3] = {255, 0, 0}, PANEL_PURPLE[3] = {160, 0, 255}, PANEL_OFF[3] = {0, 0, 0};

static inline void panelSet(uint8_t* d, const uint8_t* s) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }

PanelRing panelRing(const PanelState& s) {
  PanelRing r;
  const uint8_t* lv = PANEL_LEVEL_RGB[s.level <= 6 ? s.level : 6];
  bool alarm = (s.alarms & 0xBF) && !s.muteS;
  if (alarm)                         { panelSet(r.a, PANEL_RED);    panelSet(r.b, PANEL_OFF); r.pattern = 1; }
  else if (s.booting)                { panelSet(r.a, PANEL_LEVEL_RGB[6]); panelSet(r.b, PANEL_OFF); r.pattern = 0; }
  else if (s.msg == 2)               { panelSet(r.a, PANEL_PURPLE); panelSet(r.b, PANEL_OFF); r.pattern = 1; }
  else if (s.mode >= 1 && s.mode <= 3) { panelSet(r.a, PANEL_PURPLE); panelSet(r.b, PANEL_OFF); r.pattern = 0; }
  else if (s.bench && s.level)       { panelSet(r.a, lv);           panelSet(r.b, PANEL_PURPLE); r.pattern = 2; }
  else                               { panelSet(r.a, lv);           panelSet(r.b, PANEL_OFF); r.pattern = 0; }
  return r;
}

// ---------- drawing ----------
static inline void panelPx(uint8_t* fb, int x, int y, bool on) {
  if (x < 0 || y < 0 || x >= PANEL_W || y >= PANEL_H) return;
  uint8_t m = 0x80 >> (x & 7);
  if (on) fb[y * 16 + (x >> 3)] |= m; else fb[y * 16 + (x >> 3)] &= ~m;
}
static void panelRect(uint8_t* fb, int x, int y, int w, int h, bool on) {
  for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) panelPx(fb, i, j, on);
}
static void panelFrame(uint8_t* fb, int x, int y, int w, int h) {
  panelRect(fb, x, y, w, 1, true); panelRect(fb, x, y + h - 1, w, 1, true);
  panelRect(fb, x, y, 1, h, true); panelRect(fb, x + w - 1, y, 1, h, true);
}
static int panelTextW(const char* t, int size) { return (int)strlen(t) * 6 * size - size; }
// Draws text with its top-left at x,y; size multiplies the 5x7 font.
static void panelText(uint8_t* fb, int x, int y, const char* t, int size, bool on) {
  for (; *t; t++, x += 6 * size) {
    int c = (uint8_t)*t;
    if (c < 32 || c > 126) c = '?';
    for (int col = 0; col < 5; col++) {
      uint8_t bits = PANEL_FONT[(c - 32) * 5 + col];
      for (int row = 0; row < 8; row++)
        if (bits >> row & 1) panelRect(fb, x + col * size, y + row * size, size, size, on);
    }
  }
}
static void panelCentre(uint8_t* fb, int y, const char* t, int size, bool on) {
  panelText(fb, (PANEL_W - panelTextW(t, size)) / 2, y, t, size, on);
}
// A full-width inverted bar along the bottom with centred text.
static void panelBar(uint8_t* fb, const char* t) {
  panelRect(fb, 0, 54, PANEL_W, 10, true);
  panelCentre(fb, 55, t, 1, false);
}

void panelDraw(const PanelState& s, uint8_t* fb) {
  memset(fb, 0, PANEL_FB);
  char t[32];

  // top left: what the fan is doing
  if (s.booting)        snprintf(t, sizeof t, "STARTING");
  else if (!s.level)    snprintf(t, sizeof t, "MANUAL %u%%", s.duty);
  else if (s.level >= 6) snprintf(t, sizeof t, "MAX");
  else                  snprintf(t, sizeof t, "LEVEL %u", s.level);
  panelText(fb, 0, 0, t, 1, true);

  // top right: battery icon and volts
  panelFrame(fb, 106, 0, 20, 9);
  panelRect(fb, 126, 2, 2, 5, true);
  int span = 12600 - s.battCritMv, fill = span > 0 ? ((int)s.vbatMv - s.battCritMv) * 16 / span : 0;
  if (fill < 0) fill = 0;
  if (fill > 16) fill = 16;
  panelRect(fb, 108, 2, fill, 5, true);
  // beside it: time left when known, else volts
  if (s.runtimeMin == 0xFFFF) snprintf(t, sizeof t, "%u.%uV", s.vbatMv / 1000, (s.vbatMv % 1000) / 100);
  else if (s.runtimeMin < 60) snprintf(t, sizeof t, "%um", s.runtimeMin);
  else snprintf(t, sizeof t, "%uh%02u", s.runtimeMin / 60, s.runtimeMin % 60);
  panelText(fb, 104 - panelTextW(t, 1), 1, t, 1, true);

  // middle: flow, big, when there is one; else fan speed
  if (s.flowL != 0xFFFF) {
    snprintf(t, sizeof t, "%u", s.flowL);
    int w = panelTextW(t, 3) + 4 + panelTextW("L/min", 1);
    int x = (PANEL_W - w) / 2;
    panelText(fb, x, 15, t, 3, true);
    if (!s.calK) panelText(fb, x + panelTextW(t, 3) + 4, 19, "est", 1, true);
    panelText(fb, x + panelTextW(t, 3) + 4, 29, "L/min", 1, true);
  } else {
    snprintf(t, sizeof t, "%u", s.rpm);
    int w = panelTextW(t, 3) + 4 + panelTextW("rpm", 1);
    int x = (PANEL_W - w) / 2;
    panelText(fb, x, 15, t, 3, true);
    panelText(fb, x + panelTextW(t, 3) + 4, 29, "rpm", 1, true);
  }

  // second line: rpm and the pressure sensor, else duty
  if (s.hasDp) {
    int a = s.dpPa10 < 0 ? -s.dpPa10 : s.dpPa10;
    if (s.tempC != -128) snprintf(t, sizeof t, "%urpm %s%d.%dPa %dC", s.rpm, s.dpPa10 < 0 ? "-" : "", a / 10, a % 10, s.tempC);
    else                 snprintf(t, sizeof t, "%urpm %s%d.%dPa", s.rpm, s.dpPa10 < 0 ? "-" : "", a / 10, a % 10);
  } else snprintf(t, sizeof t, "FAN %u%%", s.duty);
  panelCentre(fb, 42, t, 1, true);

  // bottom: the one thing to know right now
  uint8_t live = s.alarms & 0xBF;
  if (s.msg == 1) { panelBar(fb, "FILTERS RESET"); return; }
  if (s.msg == 2) { panelBar(fb, "HOLD BUTTON TO CAL"); return; }
  if (live && !s.muteS) {
    for (int i = 0; i < 7; i++) if (live >> PANEL_AL_ORDER[i] & 1) { panelBar(fb, PANEL_AL_TEXT[PANEL_AL_ORDER[i]]); return; }
  }
  if (s.muteS) { snprintf(t, sizeof t, "MUTED %us", s.muteS); panelCentre(fb, 55, t, 1, true); return; }
  if (s.mode >= 1 && s.mode <= 3) { panelBar(fb, "CAL - NOT WHILE WORN"); return; }
  if (s.bench) panelBar(fb, "BENCH - NOT FOR WEAR");
}
