// =====================================================================
//  PAPR firmware  —  Stage 2: fan bench + ring button   
//
//  Two builds from this file (platformio.ini):
//   * test: FW_BENCH_ONLY 1. No alarm sound, alarms can be off, manual duty
//     and sweep allowed. NOT FOR USE WHILE WORN.
//   * real: FW_BENCH_ONLY 0. Alarms always on, buzzer sounds, no manual duty.
//  Both run the fan at full on a fault.
//  ESP32-S3-DevKitC-1, Arduino-ESP32 core 3.3.x, NimBLE-Arduino 2.x
//
//  Fitted: DevKit, TRACO, Q1 + resistors, blower plug, battery divider,
//  RGB ring button (Stage 2). SDP810 if it answers. No screen or buzzer yet.
//
//  Safety, as wired:
//   * The blower runs at FULL when its control wire is high or open.
//     GPIO12 drives an NPN that pulls the control wire LOW, so a reset,
//     a crash or GPIO12 at 0 V all mean full airflow.
//   * Boot: full speed first, then the last level used (kept in flash)
//     after 2 s, unless the app has already sent a fan command.
//   * Bluetooth disconnect: manual duty is dropped and the fan goes
//     back to the current level. It never stops on a disconnect.
//   * Levels 1-5 hold a FLOW (L/min, estimated from the venturi Δp) while
//     the SDP810 answers; without it they fall back to duty presets. The
//     flow loop never goes below 25 % duty, and a sensor fault = full fan.
//   * Sensor fault also means: a unit that has had an SDP810 starts without
//     one, or the flow reads higher than the fan can deliver at that duty
//     (needs a bag calibration; stays until power-off).
//   * Fan stalled (no tach while driven): the fan is driven at full until
//     the tach comes back (manual bench duty excepted).
//   * Calibration mode stops the blower between bag runs. It is entered only
//     by holding the ring button at power-on and letting go within 10 s
//     (a button stuck down is ignored), and left with a power cycle or the app.
//   * The same hold unlocks manual duty, the test colour, forgetting the flow
//     calibration or sensor, and Bluetooth updates, until the next power-off.
//     Without it a phone can only pick levels 1-Max and change settings.
//   * A task watchdog resets the chip (=> fan to full) if loop() hangs.
//   * Firmware update over Bluetooth (unlocked only): the fan carries on (or
//     stays stopped in calibration mode) while the new image goes into the other app slot. The restart after it is a reset
//     (fan at full, then the saved level). A new image that doesn't run for
//     20 s, three boots in a row, is dropped and the old one boots again.
// =====================================================================

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <Wire.h>
#include <esp_task_wdt.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_ota_ops.h>
#include <Update.h>
#include "flow_guard.h" // low-flow alarm and "can this flow be right?" (tested by tools/fw_sim)
#include "panel.h"     // what the screen and ring light show (shared with the app)

// ---------- build identity (reported in the `info` characteristic) ----------
#define PROTO_VERSION   1
#define FW_STAGE        2
#ifndef FW_BENCH_ONLY           // set per build in platformio.ini
#define FW_BENCH_ONLY   1      // 1 = test firmware (manual duty allowed, no alarm sound), 0 = real firmware
#endif
#define HW_BUTTON       1      // compile-time: ring button fitted (Stage 2)
#define HW_BUZZER       0      // reported to the app: buzzer known to be fitted (real firmware drives the pin either way; alarms also show on the ring and in the app)
#ifndef FW_VERSION              // set by scripts/fw_version.py in PlatformIO builds
#define FW_VERSION      "dev"
#endif
// SDP810 (b3) is probed on I2C at boot and every 5 s until found. OLED (b1): Stage 3.

// ---------- pins ----------
constexpr int PIN_FAN_PWM   = 12;  // -> 1k -> NPN base; HIGH slows the fan
constexpr int PIN_TACH      = 13;  // open collector, 2 pulses/rev
constexpr int PIN_VBAT      = 10;  // ADC1, 100k/22k divider
constexpr int PIN_VBAT_TWIN = 9;   // wired to GPIO10: input, no pulls, never driven
constexpr int PIN_SDA       = 47;  // I2C: OLED 0x3D, SDP810 0x25 (pull-ups on the OLED board)
constexpr int PIN_SCL       = 48;
constexpr int PIN_BTN       = 2;   // ring button NO contact: pull-down, HIGH = pressed
constexpr int PIN_RING_PWR  = 39;  // ring light common anode AND the switch feed: held HIGH
constexpr int PIN_RING_R    = 42;  // ring cathodes: LOW = lit (PWM, inverted)
constexpr int PIN_RING_G    = 41;
constexpr int PIN_RING_B    = 40;
constexpr int PIN_BUZZER    = 21;  // optional: -> 1k -> NPN base, HIGH = sounding. Real firmware sounds
                                   // it on alarms; test firmware holds it LOW
// Never use GPIO35-37 (octal PSRAM on some clones).

// ---------- fan PWM ----------
constexpr uint32_t PWM_HZ   = 25000;
constexpr uint8_t  PWM_BITS = 10;
constexpr uint32_t PWM_FULL = 1u << PWM_BITS;  // 1024 = output always high
constexpr float    RAMP_PCT_PER_MS = 20.0f / 100.0f;  // max 20 % per 100 ms

// ---------- timing ----------
constexpr uint32_t BOOT_FULL_MS   = 2000;
constexpr uint32_t STALL_MS       = 2000;
constexpr float    STALL_MIN_DUTY = 20.0f;
constexpr uint32_t WDT_TIMEOUT_MS = 3000;

// ---------- Bluetooth UUIDs ----------
#define UUID(n) "7b1a000" #n "-5c2e-4b8e-9b6a-3f1c0d2e9a10"
static const char* SVC_UUID  = UUID(1);
static const char* LIVE_UUID = UUID(2);
static const char* SET_UUID  = UUID(3);
static const char* CMD_UUID  = UUID(4);
static const char* INFO_UUID = UUID(6);
static const char* PANEL_UUID = UUID(7);   // ring light + screen state, notify
static const char* SCR_A_UUID = UUID(8);   // screen rows 0-31, 512 bytes, read
static const char* SCR_B_UUID = UUID(9);   // screen rows 32-63, 512 bytes, read
static const char* CAL_UUID  = UUID(5);   // bag calibration, notify
static const char* BATT_UUID = UUID(a);   // battery: charge, runtime estimate, trim, capacity
static const char* OTA_UUID  = UUID(b);   // firmware update over Bluetooth

// ---------- alarm bits / modes ----------
enum : uint8_t {
  AL_LOW_FLOW = 1 << 0, AL_FAN_MAXED = 1 << 1, AL_FILTERS = 1 << 2, AL_BATT_LOW = 1 << 3,
  AL_BATT_CRIT = 1 << 4, AL_SENSOR = 1 << 5, AL_MUTED = 1 << 6, AL_STALL = 1 << 7
};
enum : uint8_t { MODE_RUN = 0, MODE_CAL_READY = 1, MODE_CAL_FILL = 2, MODE_CAL_DONE = 3, MODE_BENCH = 4 };

// ---------- settings ----------
// settings characteristic, 28 bytes (first 12 = original protocol):
//   u16 bag L×10, u16 level1..5 (fan duty % before Stage 5),
//   u16 battery-low mV, u16 battery-critical mV   (bytes 12-15: extension)
//   u16 flow level1..5 L/min                       (bytes 16-25: extension)
//   u16 flags: b0 = alarms on                      (bytes 26-27: extension)
// A shorter write (12, 16 or 26 bytes) leaves the fields after it as they are.
// Everything here, and the last level, is kept in flash across power-offs.
struct Settings {
  uint16_t bag10     = 500;                      // 50.0 L
  uint16_t lv[5]     = {40, 55, 70, 85, 95};     // duty %: used when there's no pressure sensor
  uint16_t battLowMv = 10800;
  uint16_t battCritMv = 10200;
  uint16_t fl[5]     = {170, 185, 200, 215, 230}; // L/min held at each level when the SDP810 answers
  uint16_t flags     = 0;                        // b0 alarms on: OFF by default
} cfg;
constexpr uint16_t FLAG_ALARMS = 1;
constexpr uint8_t  CFG_VERSION = 1;   // bump if Settings changes shape: old flash copies are then ignored
float vbatTrim = 1.0f;   // multiplies the divider reading
Preferences prefs;       // keeps battery trim + thresholds across power cycles

// ---------- fan state ----------
float   fanDuty    = 100.0f;  // applied duty %, after ramp
uint8_t level      = 3;       // 1..6 (6 = Max)
bool    manual     = false;
uint8_t manualDuty = 0;
bool    bootHold   = true;    // full speed until fullUntil or a fan command
uint32_t fullUntil = BOOT_FULL_MS;   // set again on leaving calibration mode, where the fan was stopped

// ---------- tach ----------
volatile uint32_t tachCount = 0, tachLastUs = 0;
portMUX_TYPE tachMux = portMUX_INITIALIZER_UNLOCKED;
struct Snap { uint32_t n, t; };
Snap ring[11];          // 100 ms snapshots, last 1 s
uint8_t ringI = 0;
uint16_t rpm = 0;
uint32_t msSinceEdge = UINT32_MAX;

// ---------- SDP810 differential pressure (across the venturi) ----------
// Read raw on the bench from Stage 1; flow control from it comes in Stage 5.
constexpr uint8_t  SDP_ADDR     = 0x25;
constexpr uint32_t SDP_FAULT_MS = 1000;   // no good reading for 1 s = sensor fault
constexpr uint32_t SDP_CLEAR_MS = 5000;   // and it ends after 5 s with no bad reading, so a loose plug can't flicker it off
uint32_t sdpBadMs = 0;          // last failed reading
bool     sdpFound = false;      // answered at least once since boot
float    sdpPa = 0, sdpC = 0;   // last good reading
uint32_t sdpGoodMs = 0, sdpProbeMs = 0;
bool     sdpFault = false;
bool     sdpSeen  = false;      // this unit has had an SDP810 (NVS "sdpSeen"): missing = fault
bool     flowBad  = false;      // flow higher than the fan can deliver: don't trust Δp until power-off

// ---------- battery / alarms ----------
float vbatRaw = -1;     // untrimmed, filtered, volts
uint8_t alarms = 0;
bool    dutyHigh = false;
uint32_t dutyHighSince = 0;

// ---------- Bluetooth ----------
NimBLEServer* server;
NimBLECharacteristic *chLive, *chSet, *chCmd, *chInfo, *chPanel, *chScrA, *chScrB, *chCal, *chBatt, *chOta;
struct Msg { uint8_t kind, len, d[20]; };   // kind 1 = command, 2 = settings, 3 = battery
QueueHandle_t rxQ;
volatile uint32_t disconnects = 0;

// ---------- button actions (op 9 from the app, and the ring button on GPIO2) ----------
constexpr uint32_t MUTE_MS = 30000, MSG_MS = 2000;
uint32_t muteUntil = 0, msgUntil = 0;   // millis; 0 = off
uint8_t  mutedSet = 0;                  // alarms that were on when muted: a new one ends the mute
uint8_t  msgId = 0;                     // 1 = "FILTERS RESET"
uint8_t  screenFrame = 0;               // counts screen changes, sent in the panel packet

// ---------- ring button (GPIO2) and ring light (GPIO39-42), Stage 2 ----------
constexpr uint32_t BTN_DEBOUNCE_MS = 30, HOLD_MS = 3000;
constexpr uint32_t RING_PWM_HZ = 5000;
constexpr uint8_t  RING_BITS = 8;
uint8_t  btnState = 0;          // 0 up, 1 pressed, 2 held 3 s (sent in the panel packet)
bool     btnRaw = false, btnStable = false, btnHoldDone = false;
uint32_t btnRawSince = 0, btnDownAt = 0;
bool     panelDirty = false;    // send the panel packet now, not at the next 200 ms tick
PanelRing ringShown = {{0, 0, 0}, {0, 0, 0}, 0};   // what the ring is showing (after the test colour)
bool     ringTest = false;      // op 10: the app picked a test colour (bench only)
uint8_t  ringTestRgb[3] = {0, 0, 0};

// ---------- estimated flow, before the bag calibration of Stage 5 ----------
// Same constant and temperature correction as the app (K_EST in site/app/index.html).
constexpr float K_EST = 22.7f;  // L/min per sqrt(Pa)
float kFlow = K_EST;            // K in use: K_EST until a bag calibration is saved (NVS "kflow")
bool  kFromBag = false;

// ---------- bag calibration (calibration mode) ----------
// Two ways in, both needing a hand on the unit because the blower stops:
//   * the app asks (op 14), then the ring button is held 3 s within 30 s;
//   * the ring button is held at power-on and let go within 10 s (this also
//     unlocks the bench controls; the first way doesn't).
// Each run (op 1, arg = level 1, 3 or 5, or 0 for the next one; or a press of
// the ring button) runs the fan at that
// run's fixed duty into a bag of known volume taped to the hose, integrates
// sqrt(Δp) (temperature-corrected) until Δp collapses because the bag is full,
// and works out K = bag litres / ∫ sqrt(Δp) dt. Three runs that agree within
// 3 % can be saved (op 3), and from then on every flow uses that K.
constexpr uint32_t CAL_ALONE_MS  = 120000; // no phone connected this long = not a calibration: the fan starts again
constexpr uint32_t CAL_IDLE_MS   = 600000; // nor is this long without a run, phone or not
constexpr uint32_t CAL_ASK_MS    = 30000;  // time to hold the button after the app asks
constexpr float    CAL_MIN_S     = 5.0f;   // a bag that fills faster is too small to time (or no filters are fitted)
constexpr uint32_t CAL_BOOT_MS   = 10000;  // let go of the button within this to enter
constexpr uint32_t CAL_SETTLE_MS = 3000;   // no "bag full" check while the fan spins up
constexpr uint32_t CAL_FULL_MS   = 1000;   // Δp collapsed for this long = bag full
constexpr uint32_t CAL_MAX_MS    = 180000; // a run longer than this is a leak
constexpr float    CAL_DROP      = 0.35f;  // collapsed = under 35 % of the run's peak Δp
constexpr float    CAL_K_MIN = 5.0f, CAL_K_MAX = 80.0f;
static const uint8_t CAL_LV[3] = {1, 3, 5};         // what op 1 calls the runs
// Not the level presets: at 40 % through heavy filters Δp is only 1-2 Pa, so the sensor's zero
// error alone makes the runs disagree, and the fill takes minutes.
static const uint8_t CAL_DUTY[3] = {60, 75, 95};
bool     calBootHeld = false;   // button was down at power-on; waiting for release
bool     calMode = false;
uint8_t  calState = MODE_CAL_READY;   // 1 ready, 2 filling, 3 run done
struct CalRun { float k, t; } calRuns[3] = {};
uint8_t  calStatus = 0;         // 0 fewer than 3 runs, 1 agree within 3 %, 2 don't agree
bool     calAborted = false;    // the last run was stopped before the bag filled
enum : uint8_t { CR_NONE = 0, CR_SENSOR = 1, CR_STALL = 2, CR_SLOW = 3, CR_K = 4, CR_BUTTON = 5, CR_PHONE = 6, CR_FAST = 7, CR_LATCHED = 8 };
uint8_t  calWhy = CR_NONE;      // why it stopped, or why calibration couldn't start
uint32_t calAskAt = 0;          // the app asked to calibrate; waiting for the button (0 = no)
int8_t   calIdx = -1;           // run being filled: 0, 1, 2
uint32_t calT0 = 0, calBelowSince = 0, calTDrop = 0;
float    calInteg = 0, calIntegDrop = 0, calDpS = 0, calDpPeak = 0;
bool     calDirty = false;      // send the cal characteristic now
float    calIntegSet = 0;       // integral when the settle time ended
FlowCurve calCurve = {};        // flow at each run's duty, from the runs in calRuns
float    calVolts[3] = {};
FlowCurve flowCurve = {};       // saved with K (NVS "kcurve"): the flow_guard.h limit
bool     curveSaved = false;
volatile bool unlocked = false; // ring button held at power-on (read in the Bluetooth task too)

// ---------- battery charge and runtime (estimated) ----------
// There's no current sensor, so power is estimated from the fan DUTY: the San Ace
// 9BMB12P2K01's maximum is 40.8 W (3.4 A), scaled by duty². Not from rpm: a
// starved centrifugal blower spins faster while drawing less, so rpm³ overshot
// wildly (10k rpm read as 160 W). Duty² sits above the usual cube law, so the
// estimate errs short, never long. The charge
// comes from the pack's resting voltage: the reading plus the sag the current
// causes across the pack's resistance, looked up on a 3-cell Li-ion curve.
constexpr float FAN_W_MAX = 40.8f, BASE_W = 0.8f;
constexpr float PACK_R = 0.12f, PACK_V_NOM = 10.8f;   // ohms incl. wiring; 3 x 3.6 V
static const float CELL_OCV[11] = {3.00f, 3.45f, 3.58f, 3.65f, 3.71f, 3.77f, 3.84f, 3.92f, 4.00f, 4.08f, 4.20f};  // 0..100 %
uint16_t capMah = 4000;         // pack capacity, set from the app (NVS "cap"); M12 4.0 Ah by default
float    powerW = 0;            // smoothed over ~1 min
float    socPct = -1;           // smoothed over ~30 s; -1 = no pack (USB power)
uint16_t runtimeMin = 0xFFFF;   // minutes to the critical warning; 0xFFFF = unknown

// ---------- flow control: levels 1-5 hold a flow while the SDP810 answers ----------
// PI on fan duty, run every 100 ms on the estimated flow, smoothed over ~0.5 s so
// it holds the mean flow and doesn't chase each breath.
constexpr float FLOW_MIN_LPM  = 170.0f;   // never set a level below this
constexpr float FLOW_MAX_LPM  = 400.0f;
constexpr float CTL_MIN_DUTY  = 25.0f;    // the loop never asks for less
constexpr float CTL_KP        = 0.20f;    // duty % per L/min of error
constexpr float CTL_KI        = 0.18f;    // duty % per second per L/min of error
constexpr float FLOW_SMOOTH   = 0.2f;     // per 100 ms sample (~0.5 s time constant)
constexpr uint32_t FLOW_ALARM_MS = 5000;  // fan maxed must last this long
bool     flowCtl   = false;   // the loop is driving the fan right now
float    flowF     = 0;       // smoothed estimated flow, L/min
float    ctlI      = 100.0f;  // integrator, duty %
float    ctlOut    = 100.0f;  // the loop's duty request
uint32_t maxedSince = 0;                  // 0 = condition not present
FlowGuard guard;                          // slow means for the low-flow alarm and the sensor check

// ---------- firmware update over Bluetooth (ota …000B) ----------
// The app writes the new app image (firmware.bin, not the factory image) in
// chunks to the slot that isn't running; Update checks it (ESP image header
// and SHA-256) and makes it the boot slot, then the unit restarts. Chunks are
// written to flash in the Bluetooth task, so each write's response means
// "in flash"; loop() and the fan carry on meanwhile.
enum : uint8_t { OTA_IDLE = 0, OTA_RX = 1, OTA_DONE = 2, OTA_ERR = 3 };
enum : uint8_t { OE_NONE = 0, OE_SIZE = 1, OE_BEGIN = 2, OE_ORDER = 3, OE_WRITE = 4, OE_SHORT = 5,
                 OE_VERIFY = 6, OE_LINK = 7, OE_ROLLBACK = 8, OE_LOCKED = 9 };
constexpr uint8_t  OTA_TRIES = 3;          // boots that may fail before going back to the old image
constexpr uint32_t OTA_OK_MS = 20000;      // running this long = the new image is kept
volatile uint8_t  otaState = OTA_IDLE, otaErr = OE_NONE;
volatile uint32_t otaSize = 0, otaGot = 0, otaNotified = 0;
volatile bool     otaInstalled = false;    // image accepted: loop() restarts the unit
bool     otaTrial = false;                 // this boot runs an image that isn't kept yet
uint32_t otaRestartAt = 0;

// =====================================================================
//  helpers
// =====================================================================
uint8_t hwBits();
static inline void put16(uint8_t* b, int o, uint16_t v) { b[o] = v & 0xFF; b[o + 1] = v >> 8; }
static inline uint16_t get16(const uint8_t* b, int o) { return b[o] | (b[o + 1] << 8); }
static inline uint32_t get32(const uint8_t* b, int o) { return get16(b, o) | ((uint32_t)get16(b, o + 2) << 16); }

// Fixed section name so Arduino's auto-generated prototype matches.
#define TACH_ISR_ATTR __attribute__((section(".iram1.tachisr")))
void TACH_ISR_ATTR tachISR() {
  uint32_t now = micros();
  portENTER_CRITICAL_ISR(&tachMux);
  if (now - tachLastUs >= 1000) {   // ignore edges < 1 ms apart (glitches)
    tachLastUs = now;
    tachCount = tachCount + 1;
  }
  portEXIT_CRITICAL_ISR(&tachMux);
}

// Inverting stage: ledc high = transistor on = control wire low = slower.
void writeFan(float duty) {
  duty = constrain(duty, 0.0f, 100.0f);
  uint32_t v = lroundf((100.0f - duty) * PWM_FULL / 100.0f);
  ledcWrite(PIN_FAN_PWM, v);       // 0 = always low = FULL speed
}

// The SDP810 answers and its flow is believable.
bool sensorOk() { return sdpFound && !sdpFault && !flowBad; }

float targetDuty() {
  if (bootHold) return 100.0f;
  if ((sdpFault || flowBad) && !manual) return 100.0f;   // sensor fault = full fan (manual duty is bench-only)
  if (calMode)  return calState == MODE_CAL_FILL ? (float)CAL_DUTY[calIdx] : 0.0f;
  if ((alarms & AL_STALL) && !manual) return 100.0f;   // stalled: full drive until the tach is back
  if (manual)   return manualDuty;
  if (level >= 6) return 100.0f;
  if (flowCtl)  return ctlOut;
  if (!FW_BENCH_ONLY) return 100.0f;   // real firmware never runs a level it can't check: full fan
  return (float)cfg.lv[level - 1];
}

// Flow the current level asks for, or 0 when the fan isn't regulating flow.
float targetFlow() { return flowCtl ? (float)cfg.fl[level - 1] : 0.0f; }

// Alarms the unit acts on (ring, screen, button mute). With alarms off they're
// still detected and sent to the app, and a sensor fault still means full fan.
// Only bench firmware lets them be off.
uint8_t shownAlarms() { return (!FW_BENCH_ONLY || (cfg.flags & FLAG_ALARMS)) ? alarms : 0; }

uint8_t reportedLevel() {
  if (bootHold) return 6;
  if (calMode && calState == MODE_CAL_FILL) return CAL_LV[calIdx];
  return manual ? 0 : level;
}
uint8_t curMode() { return calMode ? calState : FW_BENCH_ONLY ? MODE_BENCH : MODE_RUN; }

// =====================================================================
//  tach -> rpm  (runs every 100 ms)
// =====================================================================
void tachSample() {
  uint32_t n, t;
  portENTER_CRITICAL(&tachMux);
  n = tachCount; t = tachLastUs;
  portEXIT_CRITICAL(&tachMux);
  uint32_t nowUs = micros();

  ringI = (ringI + 1) % 11;
  ring[ringI] = {n, t};
  msSinceEdge = n ? (nowUs - t) / 1000 : UINT32_MAX;

  if (n == 0 || msSinceEdge >= 1000) { rpm = 0; return; }   // no pulse for 1 s
  // Pulses counted over the time between the edges they came from:
  // 0.5 s window when the fan is fast enough, else 1 s.
  const Snap& o5  = ring[(ringI + 11 - 5) % 11];
  const Snap& o10 = ring[(ringI + 1) % 11];
  const Snap& o   = (n - o5.n >= 8) ? o5 : o10;
  uint32_t dn = n - o.n, dt = t - o.t;
  if (o.n > 0 && dn > 0 && dt > 0)
    rpm = (uint16_t)min<uint64_t>(65535, (uint64_t)dn * 30ULL * 1000000ULL / dt);  // pulses/s × 30
}

// =====================================================================
//  SDP810  (runs every 100 ms)
// =====================================================================
static uint8_t crc8(const uint8_t* d) {          // Sensirion: poly 0x31, init 0xFF, per 2-byte word
  uint8_t c = 0xFF;
  for (int i = 0; i < 2; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = (c & 0x80) ? (c << 1) ^ 0x31 : c << 1; }
  return c;
}
static bool sdpCommand(uint16_t cmd) {
  Wire.beginTransmission(SDP_ADDR);
  Wire.write(cmd >> 8); Wire.write(cmd & 0xFF);
  return Wire.endTransmission() == 0;
}
// Start continuous differential-pressure measurement, averaged until each read.
static bool sdpStart() {
  sdpCommand(0x3FF9);              // stop, in case it was already running (ignored if not)
  delay(1);
  return sdpCommand(0x3615);
}
static bool sdpRead(uint32_t nowMs) {
  if (Wire.requestFrom(SDP_ADDR, (uint8_t)9) != 9) return false;
  uint8_t b[9];
  for (int i = 0; i < 9; i++) b[i] = Wire.read();
  for (int i = 0; i < 9; i += 3) if (crc8(b + i) != b[i + 2]) return false;
  int16_t dp = (int16_t)((b[0] << 8) | b[1]), t = (int16_t)((b[3] << 8) | b[4]);
  uint16_t scale = (b[6] << 8) | b[7];
  if (scale == 0) return false;
  sdpPa = (float)dp / scale;
  sdpC  = t / 200.0f;
  sdpGoodMs = nowMs;
  return true;
}
// Lists every I2C address that answers, for wiring checks over USB.
// 0x3D = OLED, 0x25 = SDP810. Nothing at all usually means no pull-ups
// (OLED unplugged or unpowered) or GND/3.3 V not reaching the chain.
String i2cFound;
bool i2cSdaHigh = true, i2cSclHigh = true;   // idle levels before Wire.begin
bool i2cSdaPu = true, i2cSclPu = true;       // same, with the internal pull-ups on
void i2cScan() {
  String& found = i2cFound;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      char t[24];
      snprintf(t, sizeof t, " 0x%02X%s", a, a == 0x3D ? " (OLED)" : a == SDP_ADDR ? " (SDP810)" : "");
      found += t;
    }
  }
  if (!found.length()) found = " nothing answered";
}

// Remember that this unit has a sensor, so a later start without it is a fault.
void sdpRemember() {
  if (!sdpSeen) { sdpSeen = true; prefs.putBool("sdpSeen", true); }
}
void sdpSample(uint32_t nowMs) {
  if (!sdpFound) {
    if (nowMs - sdpProbeMs < (sdpFault ? 1000 : 5000) && sdpProbeMs) return;
    sdpProbeMs = nowMs ? nowMs : 1;
    if (sdpStart()) {
      sdpFound = true; sdpGoodMs = sdpBadMs = nowMs;   // a fault from starting without it ends after SDP_CLEAR_MS
      sdpRemember();
      uint8_t info[4] = {PROTO_VERSION, hwBits(), FW_STAGE, FW_BENCH_ONLY};
      chInfo->setValue(info, sizeof info);   // the app sees b3 on its next connect
      Serial.println("# SDP810 found at 0x25");
    } else {
      Wire.beginTransmission(0x3D);
      // Repeated, so it shows even if the console opened after boot.
      Serial.printf("# SDP810 still not found; OLED 0x3D %s; at boot: SDA %s, SCL %s; with internal pull-ups: SDA %s, SCL %s; scan:%s\n",
                    Wire.endTransmission() == 0 ? "answers" : "silent too",
                    i2cSdaHigh ? "high" : "LOW", i2cSclHigh ? "high" : "LOW",
                    i2cSdaPu ? "high" : "LOW", i2cSclPu ? "high" : "LOW", i2cFound.c_str());
    }
    return;
  }
  bool good = sdpRead(nowMs);
  if (!good) sdpBadMs = nowMs;
  if (!good && nowMs - sdpGoodMs >= SDP_FAULT_MS) {
    if (!sdpFault) Serial.println("# SDP810 not answering: sensor fault, fan to full");
    sdpFault = true;
    if (nowMs - sdpProbeMs >= 1000) { sdpProbeMs = nowMs; sdpStart(); }   // try to restart it
    return;
  }
  if (sdpFault && good && nowMs - sdpBadMs >= SDP_CLEAR_MS) { sdpFault = false; Serial.println("# SDP810 back"); }
}

// =====================================================================
//  battery  (runs every 100 ms)
// =====================================================================
void batterySample() {
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_VBAT);
  float v = (s / 16.0f) * 122.0f / 22.0f / 1000.0f;
  vbatRaw = (vbatRaw < 0) ? v : vbatRaw + 0.2f * (v - vbatRaw);   // ~0.5 s smoothing
}
float vbat() { return max(0.0f, vbatRaw) * vbatTrim; }
// sqrt(Δp), temperature-corrected to 20 °C: flow = K × this.
float flowPerK() {
  float t = sdpC > -60 && sdpC < 90 ? sdpC : 20.0f;
  return sqrtf(max(0.0f, sdpPa)) * sqrtf(293.15f / (t + 273.15f));
}
float estFlow() { return kFlow * flowPerK(); }

static float socFromCell(float v) {
  if (v <= CELL_OCV[0]) return 0;
  for (int i = 1; i < 11; i++)
    if (v < CELL_OCV[i]) return 10.0f * (i - 1 + (v - CELL_OCV[i - 1]) / (CELL_OCV[i] - CELL_OCV[i - 1]));
  return 100;
}
// Every second: power, charge and minutes left until the critical warning.
void batteryEstimate() {
  float d = constrain(fanDuty, 0.0f, 100.0f) / 100.0f, p = BASE_W + FAN_W_MAX * d * d;
  static uint16_t n = 0;                     // plain mean for the first minute, then ~1 min smoothing
  if (n < 60) n++;
  powerW += (p - powerW) / n;
  float v = vbat();
  if (v < 6.0f) { socPct = -1; runtimeMin = 0xFFFF; return; }   // USB power, no pack
  float s = socFromCell((v + p / v * PACK_R) / 3);
  socPct = socPct < 0 ? s : socPct + (s - socPct) / 30.0f;
  float sCrit = socFromCell(cfg.battCritMv / 3000.0f);
  float wh = max(0.0f, socPct - sCrit) / 100.0f * capMah / 1000.0f * PACK_V_NOM;
  runtimeMin = (uint16_t)min(5999L, lroundf(wh / powerW * 60.0f));
}

// Runs every 100 ms, after sdpSample(). Levels 1-5 hold cfg.fl[] while the
// SDP810 gives good readings. Anything else (no sensor, fault, Max, manual,
// boot) leaves the fan to targetDuty() and keeps the integrator at the
// current duty, so the loop picks up from there without a jump.
void flowControl() {
  bool ok = sensorOk();
  if (ok) flowF = flowF > 0 ? flowF + FLOW_SMOOTH * (estFlow() - flowF) : estFlow();
  else    flowF = 0;
  // Real firmware holds a flow only after a bag calibration: without one, a
  // leaking pressure tube can't be told from good flow.
  bool on = ok && (FW_BENCH_ONLY || curveSaved) && !manual && !bootHold && !calMode && !(alarms & AL_STALL) && level >= 1 && level <= 5;
  if (on != flowCtl) Serial.printf("# flow control %s\n", on ? "on" : "off");
  if (!on) { flowCtl = false; ctlI = ctlOut = fanDuty; return; }
  if (!flowCtl) { flowCtl = true; ctlI = fanDuty; }
  float err = cfg.fl[level - 1] - flowF;
  // Integrate only while the output isn't pinned the same way (anti-windup).
  bool pinnedHi = ctlOut >= 100.0f && err > 0, pinnedLo = ctlOut <= CTL_MIN_DUTY && err < 0;
  if (!pinnedHi && !pinnedLo) ctlI = constrain(ctlI + CTL_KI * err * 0.1f, CTL_MIN_DUTY, 100.0f);
  ctlOut = constrain(ctlI + CTL_KP * err, CTL_MIN_DUTY, 100.0f);
}

void updateAlarms(uint32_t nowMs) {
  float v = vbat(), hys = 0.2f;
  float lo = cfg.battLowMv / 1000.0f, cr = cfg.battCritMv / 1000.0f;
  if (v < lo) alarms |= AL_BATT_LOW;  else if (v > lo + hys) alarms &= ~AL_BATT_LOW;
  if (v < cr) alarms |= AL_BATT_CRIT; else if (v > cr + hys) alarms &= ~AL_BATT_CRIT;

  // Stall: duty > 20 % and no tach pulse, both for 2 s.
  if (fanDuty > STALL_MIN_DUTY) { if (!dutyHigh) { dutyHigh = true; dutyHighSince = nowMs; } }
  else dutyHigh = false;
  bool stalled = dutyHigh && nowMs - dutyHighSince >= STALL_MS && msSinceEdge >= STALL_MS;
  if (stalled != !!(alarms & AL_STALL))
    Serial.println(stalled ? "# fan stalled: no tach for 2 s, driving it at full" : "# fan turning again");
  if (stalled) alarms |= AL_STALL; else alarms &= ~AL_STALL;
  // Flow checks run at every level, Max included, on ~5 s means so breathing
  // doesn't reset them. Not in manual duty (bench) or calibration.
  if (sensorOk() && !manual && !bootHold && !calMode) {
    GuardFault gf = guard.step(sdpPa, estFlow(), fanDuty, vbatRaw, curveSaved ? &flowCurve : nullptr);
    if (gf == GF_FROZEN)
      Serial.printf("# pressure reading stuck at %.1f Pa for 20 s: sensor fault, fan to full until power-off. Check both tubes\n", sdpPa);
    else if (gf == GF_TOO_HIGH)
      Serial.printf("# %.0f L/min at %.0f %% duty is more than the fan can deliver: sensor fault, fan to full until power-off."
                    " Check the throat (-) port and tube, the filters, and recalibrate after changing filters or adapter\n",
                    guard.flow, guard.duty);
    if (gf != GF_NONE) {
      flowBad = true; calDirty = true; guard.reset();
    }
  } else guard.reset();
  if (guard.low) alarms |= AL_LOW_FLOW; else alarms &= ~AL_LOW_FLOW;
  if (sdpFault || flowBad) alarms |= AL_SENSOR; else alarms &= ~AL_SENSOR;

  // Fan maxed (only while the loop runs): at full and still 10 L/min short of the level for 5 s.
  bool maxed = flowCtl && fanDuty >= 99.5f && guard.flow < targetFlow() - 10.0f;
  if (!maxed) maxedSince = 0; else if (!maxedSince) maxedSince = nowMs ? nowMs : 1;
  if (maxedSince && nowMs - maxedSince >= FLOW_ALARM_MS) alarms |= AL_FAN_MAXED;
  else if (!maxed) alarms &= ~AL_FAN_MAXED;
  if (muteUntil && ((int32_t)(muteUntil - nowMs) <= 0 || (alarms & ~AL_MUTED & ~mutedSet))) muteUntil = 0;
  if (muteUntil) alarms |= AL_MUTED; else alarms &= ~AL_MUTED;
  if (msgUntil && (int32_t)(msgUntil - nowMs) <= 0) { msgUntil = 0; msgId = 0; }
}

// =====================================================================
//  Bluetooth
// =====================================================================
void publishSettings() {
  uint8_t b[28];
  put16(b, 0, cfg.bag10);
  for (int i = 0; i < 5; i++) put16(b, 2 + 2 * i, cfg.lv[i]);
  put16(b, 12, cfg.battLowMv);
  put16(b, 14, cfg.battCritMv);
  for (int i = 0; i < 5; i++) put16(b, 16 + 2 * i, cfg.fl[i]);
  put16(b, 26, FW_BENCH_ONLY ? cfg.flags : cfg.flags | FLAG_ALARMS);   // real firmware: always on
  chSet->setValue(b, sizeof b);
}

void publishLive() {
  uint8_t b[18];
  float v = vbat();
  bool ok = sensorOk();
  put16(b, 0, ok ? (uint16_t)min(65000L, lroundf(flowF * 10)) : 0xFFFF);   // flow L/min×10 (estimated)
  put16(b, 2, (uint16_t)(int16_t)(sdpFound ? constrain(lroundf(sdpPa * 10), -32767, 32767) : 0));  // Δp Pa×10
  put16(b, 4, rpm);
  b[6]  = (uint8_t)lroundf(fanDuty);
  b[7]  = reportedLevel();
  put16(b, 8, (uint16_t)constrain(lroundf(v * 1000), 0, 65535));
  b[10] = 0;                                  // filter %: from Stage 6
  b[11] = alarms;
  b[12] = curMode();
  b[13] = (uint8_t)(ok ? (int8_t)constrain(lroundf(sdpC), -127, 127) : INT8_MIN);  // °C, -128 = none
  put16(b, 14, calMode && calIdx >= 0 ? (uint16_t)min(65000L, lroundf(calInteg * kFlow * 10)) : 0);   // bag litres×10
  put16(b, 16, flowCtl ? (uint16_t)(targetFlow() * 10) : 0xFFFF);   // flow being held, L/min×10; 0xFFFF = duty presets
  chLive->setValue(b, sizeof b);
  chLive->notify();
}

// cal (…0005), 18 bytes: u16 K×100 in use · 3 × (u16 run K×100, u16 run s×10) for levels 1, 3, 5
//   · u8 status (0 under 3 runs, 1 agree within 3 %, 2 don't) · u8 flags (b0 K from a bag calibration,
//   b1 last run stopped before the bag filled, b2 calibration mode, b3 unlocked, b4 flow reading
//   not believable, b5 flow limit saved, b7 always 1: this firmware has the lock) · u8 why the last
//   run stopped or calibration couldn't start (CR_…) · u8 b0-1 next run (0-2, 3 = none needed),
//   b4 waiting for the ring button to be held
// The run to do next: the first one missing, or if all three are in and don't
// agree, the one furthest from the middle one. 3 = none.
uint8_t calNext() {
  for (int i = 0; i < 3; i++) if (calRuns[i].k <= 0) return i;
  if (calStatus == 1) return 3;
  float a = calRuns[0].k, b = calRuns[1].k, c = calRuns[2].k, mid = max(min(a, b), min(max(a, b), c));
  int odd = 0;
  for (int i = 1; i < 3; i++) if (fabsf(calRuns[i].k - mid) > fabsf(calRuns[odd].k - mid)) odd = i;
  return odd;
}
void publishCal() {
  uint8_t b[18];
  put16(b, 0, (uint16_t)lroundf(kFlow * 100));
  for (int i = 0; i < 3; i++) {
    put16(b, 2 + 4 * i, (uint16_t)lroundf(calRuns[i].k * 100));
    put16(b, 4 + 4 * i, (uint16_t)min(65535L, lroundf(calRuns[i].t * 10)));
  }
  b[14] = calStatus;
  b[15] = (kFromBag ? 1 : 0) | (calAborted ? 2 : 0) | (calMode ? 4 : 0) |
          (unlocked ? 8 : 0) | (flowBad ? 16 : 0) | (curveSaved ? 32 : 0) | 128;
  b[16] = calWhy;
  b[17] = calNext() | (calAskAt ? 16 : 0);
  chCal->setValue(b, sizeof b);
  chCal->notify();
}

// battery (…000A), 14 bytes: u16 vbat mV (trimmed) · u16 vbat mV before trim · u16 trim×10000
//   · u8 charge % (255 = unknown) · u8 0 · u16 minutes to critical (0xFFFF = unknown)
//   · u16 estimated power W×10 · u16 capacity mAh. Write 2 bytes (u16 mAh, 1000-12000) to set the capacity.
void publishBatt() {
  uint8_t b[14];
  put16(b, 0, (uint16_t)constrain(lroundf(vbat() * 1000), 0, 65535));
  put16(b, 2, (uint16_t)constrain(lroundf(max(0.0f, vbatRaw) * 1000), 0, 65535));
  put16(b, 4, (uint16_t)lroundf(vbatTrim * 10000));
  b[6] = socPct < 0 ? 255 : (uint8_t)lroundf(socPct);
  b[7] = 0;
  put16(b, 8, runtimeMin);
  put16(b, 10, (uint16_t)min(65535L, lroundf(powerW * 10)));
  put16(b, 12, capMah);
  chBatt->setValue(b, sizeof b);
  chBatt->notify();
}

// ---------- bag runs ----------
void calCheckRuns() {
  float lo = 1e9f, hi = 0;
  for (auto& r : calRuns) { if (r.k <= 0) { calStatus = 0; return; } lo = min(lo, r.k); hi = max(hi, r.k); }
  calStatus = (hi - lo) / lo < 0.03f ? 1 : 2;
}
void calStop(uint8_t code, const char* why) {
  calWhy = code;
  Serial.printf("# cal run at level %u stopped: %s\n", CAL_LV[calIdx], why);
  calIdx = -1; calAborted = true; calDirty = true;
  bool any = false;
  for (auto& r : calRuns) any |= r.k > 0;
  calState = any ? MODE_CAL_DONE : MODE_CAL_READY;
}
void calStart(uint8_t lv, uint32_t now) {
  int i = lv == 0 ? (calNext() < 3 ? calNext() : -1) : lv == 1 ? 0 : lv == 3 ? 1 : lv == 5 ? 2 : -1;
  if (!calMode || calState == MODE_CAL_FILL || i < 0 || bootHold) return;
  if (!sdpFound || sdpFault) { calWhy = CR_SENSOR; calDirty = true; Serial.println("# cal run refused: no pressure sensor"); return; }
  lv = CAL_LV[i];
  calWhy = CR_NONE; calIdx = i; calState = MODE_CAL_FILL; calAborted = false;
  calT0 = now; calBelowSince = 0; calInteg = calIntegDrop = calIntegSet = calDpS = calDpPeak = 0;
  calRuns[i] = {0, 0}; calStatus = 0; calDirty = true;
  Serial.printf("# cal run at level %u (%u %% duty) into a %.1f L bag\n", lv, CAL_DUTY[i], cfg.bag10 / 10.0f);
}
// Every 100 ms while a bag fills.
void calSample(uint32_t now) {
  if (!calMode || calState != MODE_CAL_FILL) return;
  if (!sdpFound || sdpFault) return calStop(CR_SENSOR, "pressure sensor fault");
  if (alarms & AL_STALL)     return calStop(CR_STALL, "fan stalled");
  if (now - calT0 > CAL_MAX_MS) return calStop(CR_SLOW, "bag not full after 3 min (leak?)");
  calInteg += flowPerK() * 0.1f / 60.0f;             // sqrt(Pa)·min: litres once multiplied by K
  calDpS += 0.3f * (sdpPa - calDpS);
  calDpPeak = max(calDpPeak, calDpS);
  if (now - calT0 < CAL_SETTLE_MS) { calIntegSet = calInteg; return; }
  if (!(calDpPeak > 2.0f && calDpS < CAL_DROP * calDpPeak)) { calBelowSince = 0; return; }
  if (!calBelowSince) { calBelowSince = now; calIntegDrop = calInteg; calTDrop = now; }
  if (now - calBelowSince < CAL_FULL_MS) return;
  float k = calIntegDrop > 0 ? (cfg.bag10 / 10.0f) / calIntegDrop : 0, t = (calTDrop - calT0) / 1000.0f;
  if (t < CAL_MIN_S) return calStop(CR_FAST, "bag full in under 5 s (bag too small, or no filters?)");
  if (k < CAL_K_MIN || k > CAL_K_MAX) return calStop(CR_K, "K out of range (check the bag volume and the tubes)");
  calRuns[calIdx] = {k, t};
  // Flow once the fan was up to speed (the whole run's average if it was too short to tell).
  float ts = t - CAL_SETTLE_MS / 1000.0f;
  calCurve.duty[calIdx] = fanDuty;
  calCurve.lpm[calIdx] = ts > 2 ? k * (calIntegDrop - calIntegSet) / (ts / 60.0f) : cfg.bag10 / 10.0f / (t / 60.0f);
  calVolts[calIdx] = max(0.0f, vbatRaw);
  Serial.printf("# cal run at level %u: bag full in %.1f s, K %.2f\n", CAL_LV[calIdx], t, k);
  calIdx = -1; calState = MODE_CAL_DONE; calCheckRuns(); calDirty = true;
}

// The app wants to calibrate. The blower keeps running until someone holds the button.
void calAsk(uint32_t now) {
  if (calMode) return;
  calWhy = !sdpFound || sdpFault ? CR_SENSOR : flowBad ? CR_LATCHED : (alarms & AL_STALL) ? CR_STALL : CR_NONE;
  calAskAt = calWhy ? 0 : now ? now : 1;
  calDirty = true;
  Serial.println(calWhy ? "# calibration refused: clear the sensor or fan fault first" : "# calibration asked for: hold the ring button 3 s within 30 s. NOT WHILE WORN");
}
void calEnter() {
  calMode = true; calAskAt = 0; calWhy = CR_NONE; calAborted = false; calState = MODE_CAL_READY; manual = false; bootHold = false;
  memset(calRuns, 0, sizeof calRuns); calStatus = 0; calDirty = true;
  Serial.println("# calibration mode: blower stopped between bag runs. NOT WHILE WORN");
}

// Ring light and screen: computed here, sent to the app as they are.
// panel (…0007), 10 bytes: ring a RGB · ring b RGB · pattern · mute s left · message · screen frame #
// screen (…0008 / …0009): the 128×64 picture, 1 bit per pixel, MSB = leftmost, 16 bytes per row.
void publishPanel(uint32_t now, bool force) {
  PanelState ps;
  ps.level = reportedLevel(); ps.booting = bootHold; ps.duty = (uint8_t)lroundf(fanDuty); ps.rpm = rpm;
  ps.vbatMv = (uint16_t)constrain(lroundf(vbat() * 1000), 0, 65535); ps.battCritMv = cfg.battCritMv;
  ps.alarms = shownAlarms(); ps.mode = curMode(); ps.bench = FW_BENCH_ONLY;
  ps.hasDp = sensorOk();
  ps.dpPa10 = (int16_t)constrain(lroundf(sdpPa * 10), -32767, 32767);
  ps.tempC = ps.hasDp ? (int8_t)constrain(lroundf(sdpC), -127, 127) : INT8_MIN;
  ps.muteS = muteUntil ? (uint8_t)(((muteUntil - now) + 999) / 1000) : 0;
  ps.msg = msgId ? msgId : calAskAt ? 2 : 0;
  ps.flowL = ps.hasDp ? (uint16_t)min(9999L, lroundf(estFlow())) : 0xFFFF;
  ps.calK = kFromBag; ps.runtimeMin = runtimeMin;

  static uint8_t fb[PANEL_FB], last[PANEL_FB];
  panelDraw(ps, fb);
  if (memcmp(fb, last, PANEL_FB)) {
    memcpy(last, fb, PANEL_FB);
    screenFrame++;
    chScrA->setValue(fb, 512);
    chScrB->setValue(fb + 512, 512);
    // Stage 3: the same buffer goes to the OLED here.
  }
  PanelRing r = panelRing(ps);
  if (ringTest) { panelSet(r.a, ringTestRgb); panelSet(r.b, PANEL_OFF); r.pattern = 0; }
  ringShown = r;
  uint8_t b[12] = {r.a[0], r.a[1], r.a[2], r.b[0], r.b[1], r.b[2], r.pattern, ps.muteS, ps.msg, screenFrame,
                   btnState, (uint8_t)(ringTest ? 1 : 0)};
  static uint8_t lastP[12];
  bool changed = memcmp(b, lastP, sizeof b) != 0;
  chPanel->setValue(b, sizeof b);
  if (changed || force) { memcpy(lastP, b, sizeof b); chPanel->notify(); }
}

// Drives the ring LEDs from ringShown: common anode, so a cathode PWM'd LOW lights it.
// Same timing as the app: pattern 1 blinks a/off at 2 Hz, pattern 2 alternates a/b at 1 Hz.
void ringOutput(uint32_t now) {
  const PanelRing& r = ringShown;
  const uint8_t* c = r.pattern == 1 ? (now % 500 < 250 ? r.a : r.b)
                   : r.pattern == 2 ? (now % 1000 < 500 ? r.a : r.b) : r.a;
  static int last = -1;
  int key = c[0] << 16 | c[1] << 8 | c[2];
  if (key == last) return;
  last = key;
  ledcWrite(PIN_RING_R, 255 - c[0]);   // 255 = always high = off
  ledcWrite(PIN_RING_G, 255 - c[1]);
  ledcWrite(PIN_RING_B, 255 - c[2]);
}

// Real firmware only. Urgent alarms beep fast; the rest chirp every 5 s.
void buzzerOutput(uint32_t now) {
  if (FW_BENCH_ONLY) return;   // the pin stays LOW from setup()
  uint8_t a = muteUntil ? 0 : shownAlarms() & ~AL_MUTED;
  constexpr uint8_t URGENT = AL_LOW_FLOW | AL_BATT_CRIT | AL_SENSOR | AL_STALL;
  bool on = a & URGENT ? now % 400 < 200 : a ? now % 5000 < 100 : false;
  static bool last = false;
  if (on != last) { last = on; digitalWrite(PIN_BUZZER, on ? HIGH : LOW); }
}

// Ring button, every 10 ms: 30 ms debounce. Released before 3 s = press;
// held 3 s = long hold (fires once, while still held). Same code as op 9.
void buttonPress(uint32_t now);
void buttonHold(uint32_t now);
void buttonSample(uint32_t now) {
  bool raw = digitalRead(PIN_BTN) == HIGH;
  if (raw != btnRaw) { btnRaw = raw; btnRawSince = now; }
  if (raw != btnStable && now - btnRawSince >= BTN_DEBOUNCE_MS) {
    btnStable = raw;
    if (raw) { btnDownAt = now; btnHoldDone = false; btnState = 1; Serial.println("# button down"); }
    else {
      if (!btnHoldDone) buttonPress(now);
      btnState = 0;
      Serial.printf("# button up after %lu ms\n", (unsigned long)(now - btnDownAt));
    }
    panelDirty = true;
  }
  if (btnStable && !btnHoldDone && now - btnDownAt >= HOLD_MS) {
    btnHoldDone = true; btnState = 2; buttonHold(now); panelDirty = true;
  }
}

// ota (…000B), read/notify: u8 state (0 idle, 1 receiving, 2 installed, restarting, 3 error)
//   · u8 error · u32 bytes received · u32 largest image that fits · firmware version (ASCII, the rest)
// Write: 1,u32 size = begin · 2,u32 offset,data = chunk (in order) · 3 = end · 4 = cancel.
void publishOta(bool notify) {
  const esp_partition_t* p = esp_ota_get_next_update_partition(NULL);
  uint8_t b[10 + 40];
  size_t vl = min(strlen(FW_VERSION), (size_t)40);
  uint32_t got = otaGot, slot = p ? p->size : 0;
  b[0] = otaState; b[1] = otaErr;
  put16(b, 2, got & 0xFFFF);  put16(b, 4, got >> 16);
  put16(b, 6, slot & 0xFFFF); put16(b, 8, slot >> 16);
  memcpy(b + 10, FW_VERSION, vl);
  chOta->setValue(b, 10 + vl);
  if (notify) chOta->notify();
}
void otaFail(uint8_t e) {
  if (Update.isRunning()) Update.abort();
  otaState = OTA_ERR; otaErr = e;
  Serial.printf("# update failed: error %u at %lu of %lu bytes (%s); the old firmware stays\n", e,
                (unsigned long)otaGot, (unsigned long)otaSize, Update.errorString());
  publishOta(true);
}
// Runs in the Bluetooth task.
void otaRx(const uint8_t* d, size_t n) {
  if (!n || otaInstalled) return;
  if (d[0] == 1 && n >= 5) {                      // begin
    if (!unlocked) return otaFail(OE_LOCKED);
    if (Update.isRunning()) Update.abort();
    otaGot = otaNotified = 0; otaSize = get32(d, 1); otaErr = OE_NONE;
    const esp_partition_t* p = esp_ota_get_next_update_partition(NULL);
    if (!p || otaSize < 1024 || otaSize > p->size) return otaFail(OE_SIZE);
    if (!Update.begin(otaSize, U_FLASH)) return otaFail(OE_BEGIN);
    otaState = OTA_RX;
    Serial.printf("# update: receiving %lu bytes into %s\n", (unsigned long)otaSize, p->label);
    publishOta(true);
  } else if (d[0] == 2 && n > 5) {                // chunk
    if (otaState != OTA_RX) return;
    uint32_t off = get32(d, 1), len = n - 5;
    if (off != otaGot) return otaFail(OE_ORDER);
    if (otaGot + len > otaSize) return otaFail(OE_SIZE);
    if (Update.write((uint8_t*)d + 5, len) != len) return otaFail(OE_WRITE);
    otaGot = otaGot + len;
    if (otaGot - otaNotified >= 32768) { otaNotified = otaGot; publishOta(true); }
  } else if (d[0] == 3) {                         // end: check the image and make it the boot slot
    if (otaState != OTA_RX) return;
    if (otaGot != otaSize) return otaFail(OE_SHORT);
    if (!Update.end()) return otaFail(OE_VERIFY);
    otaState = OTA_DONE; otaInstalled = true;
    Serial.println("# update: image checked and installed");
    publishOta(true);
  } else if (d[0] == 4) {                         // cancel
    if (Update.isRunning()) Update.abort();
    otaState = OTA_IDLE; otaErr = OE_NONE; otaGot = 0;
    Serial.println("# update cancelled");
    publishOta(true);
  }
}
class OtaCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& ci) override {
    NimBLEAttValue v = c->getValue();
    otaRx(v.data(), v.size());
  }
};

// At boot: is this an image on trial after an update? Too many boots without
// reaching OTA_OK_MS = go back to the other slot (the firmware that sent it).
void otaBootCheck() {
  if (prefs.getBool("otaBack", false)) {   // the old firmware again, after the new one failed
    prefs.remove("otaBack"); otaState = OTA_ERR; otaErr = OE_ROLLBACK;
  }
  uint8_t tries = prefs.getUChar("otaTry", 0);
  if (!tries) return;
  const esp_partition_t* run = esp_ota_get_running_partition();
  if (!run || prefs.getULong("otaPart", 0) != run->address) {
    // Not the new image: the bootloader already went back to this one.
    prefs.remove("otaTry"); prefs.remove("otaPart");
    otaState = OTA_ERR; otaErr = OE_ROLLBACK;
    Serial.println("# the last update didn't start: back on this firmware");
    return;
  }
  if (tries > OTA_TRIES) {
    prefs.remove("otaTry"); prefs.remove("otaPart");
    const esp_partition_t* old = esp_ota_get_next_update_partition(NULL);
    Serial.printf("# new firmware failed %u boots: going back to %s\n", OTA_TRIES, old ? old->label : "?");
    if (old && esp_ota_set_boot_partition(old) == ESP_OK) { prefs.putBool("otaBack", true); Serial.flush(); esp_restart(); }
    return;
  }
  prefs.putUChar("otaTry", tries + 1);
  otaTrial = true;
  Serial.printf("# new firmware on trial, boot %u of %u\n", tries, OTA_TRIES);
}

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& ci) override {
    Serial.printf("# BLE connected %s\n", ci.getAddress().toString().c_str());
  }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& ci, int reason) override {
    disconnects = disconnects + 1;
    Serial.printf("# BLE disconnected, reason 0x%X\n", reason);
    if (otaState == OTA_RX) {
      Update.abort(); otaState = OTA_ERR; otaErr = OE_LINK; publishOta(false);
      Serial.println("# update stopped: link lost (the old firmware stays)");
    }
    NimBLEDevice::startAdvertising();
  }
};

class WriteCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& ci) override {
    NimBLEAttValue v = c->getValue();
    Msg m;
    m.kind = (c == chCmd) ? 1 : (c == chBatt) ? 3 : 2;
    m.len = (uint8_t)min<size_t>(v.size(), sizeof m.d);
    memcpy(m.d, v.data(), m.len);
    xQueueSend(rxQ, &m, 0);     // handled in loop(), never in the BLE task
  }
};

// Press: mutes a sounding alarm for 30 s; otherwise steps 1-2-3-4-5-Max-1
// (from manual duty it goes back to the level).
void buttonPress(uint32_t now) {
  if (calMode) {   // calibration: a press stops a run, or starts the next one; levels don't change
    if (calState == MODE_CAL_FILL) calStop(CR_BUTTON, "button pressed");
    else calStart(0, now);
    return;
  }
  bool muted = muteUntil && (int32_t)(muteUntil - now) > 0;
  if ((shownAlarms() & ~AL_MUTED) && !muted) {
    mutedSet = alarms;
    muteUntil = now + MUTE_MS; if (!muteUntil) muteUntil = 1;
    Serial.println("# button: alarm muted 30 s");
    return;
  }
  if (manual) manual = false;
  else { level = level >= 6 ? 1 : level + 1; prefs.putUChar("lvl", level); }
  bootHold = false;
  Serial.printf("# button: level %u\n", level);
}
// 3 s hold: filters replaced (the reset itself comes in Stage 6).
void buttonHold(uint32_t now) {
  if (calAskAt && (int32_t)(btnDownAt - calAskAt) >= 0) return calEnter();   // the app asked first, then the button went down
  msgId = 1; msgUntil = now + MSG_MS; if (!msgUntil) msgUntil = 1;
  Serial.println("# button held: filters replaced");
}

// Battery calibration: the reading is multiplied by measured / untrimmed reading.
// 0.5-1.5 is accepted, so a divider resistor one value off (e.g. 33k for 22k,
// which reads about 1.38× high) can still be corrected. 0 mV = trim back to 1.
constexpr float TRIM_MIN = 0.5f, TRIM_MAX = 1.5f;
void setTrim(uint16_t measuredMv) {
  if (measuredMv == 0) { vbatTrim = 1.0f; prefs.putFloat("trim", vbatTrim); Serial.println("# battery trim reset to 1"); return; }
  if (vbatRaw < 3.0f) { Serial.println("# trim refused: no battery reading"); return; }
  float t = measuredMv / 1000.0f / vbatRaw;
  if (t < TRIM_MIN || t > TRIM_MAX) { Serial.printf("# trim %.3f refused (outside 0.5-1.5)\n", t); return; }
  vbatTrim = t;
  prefs.putFloat("trim", vbatTrim);
  socPct = -1;   // start the charge estimate again from the corrected voltage
  Serial.printf("# battery trim %.4f (%.3f V before trim, %.3f V measured)\n", vbatTrim, vbatRaw, measuredMv / 1000.0f);
}

void handleBatteryWrite(const uint8_t* d, uint8_t len) {
  if (len == 2) {
    uint16_t c = get16(d, 0);
    if (c >= 1000 && c <= 12000) { capMah = c; prefs.putUShort("cap", c); Serial.printf("# battery capacity %u mAh\n", c); }
  }
  publishBatt();
}

void handleCommand(uint8_t op, uint8_t arg) {
  switch (op) {
    case 1:  // bag run at level 1, 3 or 5, 0 = the next one needed, 255 = stop (calibration mode)
      if (arg != 255) calStart(arg, millis());
      else if (calMode && calState == MODE_CAL_FILL) calStop(CR_PHONE, "stopped from the app");
      break;
    case 3:  // arg 0: save the three runs' mean K (they must agree); arg 1: back to the default K
      if (arg == 0 && calStatus == 1) {
        kFlow = (calRuns[0].k + calRuns[1].k + calRuns[2].k) / 3; kFromBag = true;
        prefs.remove("kcurve");   // first, so losing power here can't leave the new K with the old curve
        prefs.putFloat("kflow", kFlow);
        flowCurve = calCurve;
        flowCurve.volts = (calVolts[0] + calVolts[1] + calVolts[2]) / 3;
        curveSaved = curveOk(flowCurve);
        if (curveSaved) prefs.putBytes("kcurve", &flowCurve, sizeof flowCurve);
        Serial.printf("# clean-filter flow %.0f / %.0f / %.0f L/min at %.0f / %.0f / %.0f %% duty%s\n",
                      flowCurve.lpm[0], flowCurve.lpm[1], flowCurve.lpm[2], flowCurve.duty[0], flowCurve.duty[1], flowCurve.duty[2],
                      curveSaved ? "" : ": not usable, so the sensor check stays off");
        memset(calRuns, 0, sizeof calRuns); calStatus = 0;
        if (calMode && calState != MODE_CAL_FILL) calState = MODE_CAL_READY;
        Serial.printf("# K %.2f saved from the bag runs\n", kFlow);
      } else if (arg == 1 && unlocked) {
        kFlow = K_EST; kFromBag = false; prefs.remove("kflow");
        curveSaved = false; prefs.remove("kcurve");
        Serial.printf("# K back to the default %.1f\n", K_EST);
      }
      calDirty = true;
      break;
    case 4:  // discard runs (stops one that is filling)
      if (calMode && calState == MODE_CAL_FILL) calStop(CR_PHONE, "discarded");
      memset(calRuns, 0, sizeof calRuns); calStatus = 0; calAborted = false; calWhy = CR_NONE;
      if (calMode) calState = MODE_CAL_READY;
      calDirty = true;
      break;
    case 12:  // leave calibration mode
      if (calMode) {
        if (calState == MODE_CAL_FILL) calStop(CR_PHONE, "left calibration mode");
        calMode = false; calDirty = true; bootHold = true; fullUntil = millis() + BOOT_FULL_MS;
        Serial.println("# calibration mode off");
      }
      break;
    case 5:  // set level 1..6
      if (calMode) break;
      if (arg >= 1 && arg <= 6) { level = arg; manual = false; bootHold = false; prefs.putUChar("lvl", level); }
      break;
    case 6:  // manual duty 0..100 (bench only, unlocked)
      if (FW_BENCH_ONLY && unlocked && !calMode && arg <= 100) { manual = true; manualDuty = arg; bootHold = false; }
      break;
    case 7:  // leave manual
      manual = false; bootHold = false;
      break;
    case 8:  // battery trim: arg = measured V×10 − 100 (op 11 does the same to the millivolt)
      setTrim((arg + 100) * 100);
      break;
    case 9:  // button: 1 = press, 2 = 3 s hold. Same code the ring button uses from Stage 2.
      if (arg == 1) buttonPress(millis());
      else if (arg == 2) buttonHold(millis());
      break;
    case 14:  // arg 0: calibrate, once the ring button is held (calAsk); arg 1: never mind
      if (arg == 0) calAsk(millis());
      else if (calAskAt) { calAskAt = 0; calDirty = true; }
      break;
    case 13:  // the pressure sensor was taken out on purpose: stop treating it as a fault (unlocked)
      if (!FW_BENCH_ONLY || !unlocked || sdpFound) break;
      sdpSeen = false; sdpFault = false; prefs.remove("sdpSeen");
      Serial.println("# pressure sensor forgotten: levels are duty presets, with no flow alarms");
      break;
    default:  // 2 filters (Stage 6): ignored here; 10 and 11 are in loop()
      break;
  }
}

// Checks levels, flows and battery thresholds; anything out of range is
// replaced from `keep`. Used for app writes and for what comes back from flash.
bool levelsOk(const uint16_t* lv) {
  for (int i = 0; i < 5; i++) if (lv[i] < 25 || lv[i] > 100 || (i && lv[i] <= lv[i - 1])) return false;
  return true;
}
bool flowsOk(const uint16_t* f) {
  for (int i = 0; i < 5; i++) if (f[i] < FLOW_MIN_LPM || f[i] > FLOW_MAX_LPM || (i && f[i] <= f[i - 1])) return false;
  return true;
}
bool battOk(uint16_t lo, uint16_t cr) { return lo >= 9000 && lo <= 14000 && cr >= 8500 && cr + 100 <= lo; }

void saveCfg() {
  prefs.putUChar("cfgv", CFG_VERSION);
  prefs.putBytes("cfg", &cfg, sizeof cfg);
}
void loadCfg() {
  Settings n;
  if (prefs.getUChar("cfgv", 0) == CFG_VERSION && prefs.getBytes("cfg", &n, sizeof n) == sizeof n) {
    Settings def;
    if (n.bag10 < 100 || n.bag10 > 2000) n.bag10 = def.bag10;
    if (!levelsOk(n.lv)) memcpy(n.lv, def.lv, sizeof n.lv);
    if (!flowsOk(n.fl))  memcpy(n.fl, def.fl, sizeof n.fl);
    if (!battOk(n.battLowMv, n.battCritMv)) { n.battLowMv = def.battLowMv; n.battCritMv = def.battCritMv; }
    n.flags &= FLAG_ALARMS;
    cfg = n;
  } else {
    // First boot with this firmware: keep battery thresholds saved by older builds.
    uint16_t lo = prefs.getUShort("blo", cfg.battLowMv), cr = prefs.getUShort("bcr", cfg.battCritMv);
    if (battOk(lo, cr)) { cfg.battLowMv = lo; cfg.battCritMv = cr; }
  }
  uint8_t l = prefs.getUChar("lvl", 3);
  level = (l >= 1 && l <= 6) ? l : 3;
}

void handleSettings(const uint8_t* d, uint8_t len) {
  if (len != 12 && len != 16 && len != 26 && len != 28) { publishSettings(); return; }
  Settings n = cfg;
  n.bag10 = constrain(get16(d, 0), 100, 2000);            // 10-200 L
  uint16_t v[5];
  for (int i = 0; i < 5; i++) v[i] = get16(d, 2 + 2 * i);
  if (levelsOk(v)) memcpy(n.lv, v, sizeof v);                // reject bad levels
  if (len >= 26) {
    for (int i = 0; i < 5; i++) v[i] = get16(d, 16 + 2 * i);
    if (flowsOk(v)) memcpy(n.fl, v, sizeof v);               // reject bad flows
  }
  if (len >= 16) {
    uint16_t lo = get16(d, 12), cr = get16(d, 14);
    if (battOk(lo, cr)) { n.battLowMv = lo; n.battCritMv = cr; }
  }
  if (len >= 28) {
    if (FW_BENCH_ONLY) n.flags = get16(d, 26) & FLAG_ALARMS;   // real firmware keeps the saved choice for the test build
    if ((n.flags ^ cfg.flags) & FLAG_ALARMS) Serial.printf("# alarms %s\n", n.flags & FLAG_ALARMS ? "on" : "off");
  }
  bool changed = memcmp(&n, &cfg, sizeof n) != 0;
  cfg = n;
  if (changed) { saveCfg(); panelDirty = true; }
  publishSettings();   // the app reads this back to see what was accepted
}

uint8_t hwBits() {
  return (HW_BUTTON ? 1 : 0) | (HW_BUZZER ? 4 : 0) | (sdpFound ? 8 : 0);
}

void setupBle() {
  NimBLEDevice::init("PAPR");
  NimBLEDevice::setMTU(517);   // the 512-byte screen halves then read in one or two packets
  server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  NimBLEService* svc = server->createService(SVC_UUID);
  static WriteCb writeCb;

  chLive = svc->createCharacteristic(LIVE_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  chSet  = svc->createCharacteristic(SET_UUID,  NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE);
  chCmd  = svc->createCharacteristic(CMD_UUID,  NIMBLE_PROPERTY::WRITE);
  chInfo = svc->createCharacteristic(INFO_UUID, NIMBLE_PROPERTY::READ);
  chPanel = svc->createCharacteristic(PANEL_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  chScrA  = svc->createCharacteristic(SCR_A_UUID, NIMBLE_PROPERTY::READ, 512);
  chScrB  = svc->createCharacteristic(SCR_B_UUID, NIMBLE_PROPERTY::READ, 512);
  chCal   = svc->createCharacteristic(CAL_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  chBatt  = svc->createCharacteristic(BATT_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY);
  chSet->setCallbacks(&writeCb);
  chCmd->setCallbacks(&writeCb);
  chBatt->setCallbacks(&writeCb);
  chOta = svc->createCharacteristic(OTA_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY, 512);
  static OtaCb otaCb;
  chOta->setCallbacks(&otaCb);

  uint8_t info[4] = {PROTO_VERSION, hwBits(), FW_STAGE, FW_BENCH_ONLY};
  chInfo->setValue(info, sizeof info);
  publishSettings();
  publishLive();
  publishPanel(millis(), false);
  publishCal();
  publishBatt();
  publishOta(false);

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName("PAPR");
  adv->addServiceUUID(SVC_UUID);
  adv->start();
}

// =====================================================================
//  setup / loop
// =====================================================================
void setup() {
  // 1. Fan to FULL before anything else: GPIO12 low = transistor off.
  pinMode(PIN_FAN_PWM, OUTPUT);
  digitalWrite(PIN_FAN_PWM, LOW);
  // Then the buzzer off, in both builds. Its 100k turns it on until here; the
  // buzzer sounding with no ESP32 running is wanted (a dead-controller alarm),
  // so nothing may hold this pin through a reset. Harmless with no buzzer.
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  bool pwmOk = ledcAttach(PIN_FAN_PWM, PWM_HZ, PWM_BITS);
  if (pwmOk) writeFan(100);   // if it failed, GPIO12 stays low = full speed

  Serial.begin(115200);
  if (!pwmOk) Serial.println("# ERROR: PWM attach failed - fan held at full");

  // 2. Pins that must stay passive.
  pinMode(PIN_VBAT_TWIN, INPUT);
  gpio_pullup_dis((gpio_num_t)PIN_VBAT_TWIN);
  gpio_pulldown_dis((gpio_num_t)PIN_VBAT_TWIN);
  gpio_pullup_dis((gpio_num_t)PIN_VBAT);
  gpio_pulldown_dis((gpio_num_t)PIN_VBAT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_VBAT, ADC_11db);

  // 2b. Ring light off, then its anode high (it also feeds the button's switch).
  bool ringOk = true;
  for (int p : {PIN_RING_R, PIN_RING_G, PIN_RING_B}) {
    pinMode(p, OUTPUT); digitalWrite(p, HIGH);   // cathode high = off
    ringOk &= ledcAttach(p, RING_PWM_HZ, RING_BITS);
    ledcWrite(p, 255);
  }
  if (!ringOk) Serial.println("# ERROR: ring light PWM attach failed");
  pinMode(PIN_RING_PWR, OUTPUT);
  digitalWrite(PIN_RING_PWR, HIGH);
  pinMode(PIN_BTN, INPUT_PULLDOWN);
  // Ring button held at power-on: calibration mode once it is let go (loop()).
  delay(30);
  if (HW_BUTTON && digitalRead(PIN_BTN) == HIGH) {
    calBootHeld = true;
    btnRaw = btnStable = true; btnHoldDone = true; btnState = 1;   // its release is not a press
  }

  // 3. Tach.
  pinMode(PIN_TACH, INPUT_PULLUP);
  attachInterrupt(PIN_TACH, tachISR, FALLING);

  // 4. Stored battery calibration.
  prefs.begin("papr", false);
  vbatTrim = prefs.getFloat("trim", 1.0f);
  if (!(vbatTrim >= TRIM_MIN && vbatTrim <= TRIM_MAX)) vbatTrim = 1.0f;
  capMah = prefs.getUShort("cap", capMah);
  if (capMah < 1000 || capMah > 12000) capMah = 4000;
  if (prefs.isKey("kflow")) {
    float k = prefs.getFloat("kflow", K_EST);
    if (k >= CAL_K_MIN && k <= CAL_K_MAX) { kFlow = k; kFromBag = true; }
    if (kFromBag && prefs.getBytes("kcurve", &flowCurve, sizeof flowCurve) == sizeof flowCurve) curveSaved = curveOk(flowCurve);
  }
  loadCfg();   // levels, flows, bag, battery thresholds, alarms on/off, last level
  otaBootCheck();   // after an update: keep the new firmware, or go back to the old one

  // 5. I2C for the pressure sensor (OLED joins in Stage 3).
  // Both lines idle high through the OLED board's pull-ups; low = none.
  pinMode(PIN_SDA, INPUT); pinMode(PIN_SCL, INPUT);
  delay(2);
  bool sdaHigh = i2cSdaHigh = digitalRead(PIN_SDA), sclHigh = i2cSclHigh = digitalRead(PIN_SCL);
  // Again with the ESP32's internal pull-ups (~45k): LOW now means the
  // line is held to ground (a short, or a device holding it), not floating.
  pinMode(PIN_SDA, INPUT_PULLUP); pinMode(PIN_SCL, INPUT_PULLUP);
  delay(2);
  i2cSdaPu = digitalRead(PIN_SDA); i2cSclPu = digitalRead(PIN_SCL);
  // 50 kHz and the internal pull-ups, so a bench build without the OLED (or
  // external pull-ups) still talks to the SDP810 over short wires.
  Wire.begin(PIN_SDA, PIN_SCL, 50000);
  gpio_pullup_en((gpio_num_t)PIN_SDA);
  gpio_pullup_en((gpio_num_t)PIN_SCL);
  Wire.setTimeOut(20);
  i2cScan();   // before the watchdog starts: a bus with no pull-ups can be slow
  sdpFound = sdpStart();
  sdpGoodMs = sdpProbeMs = millis();
  sdpSeen = prefs.getBool("sdpSeen", false);
  if (sdpFound) sdpRemember();
  else if (sdpSeen || !FW_BENCH_ONLY) sdpFault = true;   // it was there before, or it's the real firmware: full fan until it answers

  rxQ = xQueueCreate(16, sizeof(Msg));
  setupBle();

  // 6. Watchdog: if loop() stops, the chip resets and the fan goes to full.
  esp_task_wdt_config_t wdt = {.timeout_ms = WDT_TIMEOUT_MS, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&wdt) != ESP_OK) esp_task_wdt_init(&wdt);
  esp_task_wdt_add(NULL);

  Serial.println(FW_BENCH_ONLY ? "# PAPR TEST firmware, Stage 2 - no alarm sound, BENCH ONLY, NOT FOR USE WHILE WORN"
                               : "# PAPR REAL firmware, Stage 2 - alarms always on");
  // Why the last reset happened: BROWNOUT points at the 5 V supply or ground.
  static const char* RST[] = {"UNKNOWN", "POWERON", "EXT", "SW", "PANIC", "INT_WDT", "TASK_WDT",
                              "WDT", "DEEPSLEEP", "BROWNOUT", "SDIO", "USB", "JTAG", "EFUSE", "PWR_GLITCH", "CPU_LOCKUP"};
  int rr = (int)esp_reset_reason();
  Serial.printf("# firmware %s, running from %s\n", FW_VERSION, esp_ota_get_running_partition()->label);
  Serial.printf("# reset reason: %s\n", rr >= 0 && rr < (int)(sizeof RST / sizeof *RST) ? RST[rr] : "?");
  Serial.printf("# battery trim %.4f, low %u mV, critical %u mV, alarms %s, level %u after boot\n", vbatTrim, cfg.battLowMv, cfg.battCritMv,
                !FW_BENCH_ONLY || (cfg.flags & FLAG_ALARMS) ? "on" : "off", level);
  Serial.printf("# I2C idle: SDA %s, SCL %s%s\n", sdaHigh ? "high" : "LOW", sclHigh ? "high" : "LOW",
                sdaHigh && sclHigh ? "" : " (no pull-up: OLED unplugged or unpowered, or that wire is off)");
  Serial.printf("# I2C with internal pull-ups: SDA %s, SCL %s%s\n", i2cSdaPu ? "high" : "LOW", i2cSclPu ? "high" : "LOW",
                i2cSdaPu && i2cSclPu ? "" : " (held to ground: look for a short on that wire)");
  Serial.printf("# I2C scan:%s\n", i2cFound.c_str());
  Serial.printf("# SDP810 %s\n", sdpFound ? "found at 0x25" : sdpFault ? "MISSING: sensor fault, fan at full" : "not found (retrying every 5 s)");
  Serial.printf("# flow K %.2f (%s), sensor check %s, battery %u mAh\n", kFlow, kFromBag ? "bag calibration" : "default",
                curveSaved ? "on" : "OFF until a bag calibration is saved", capMah);
  if (calBootHeld) Serial.println("# button held at power-on: let go within 10 s for calibration mode");
  Serial.println("# ms,duty,rpm,vbat,dp_pa,temp_c,est_lpm,target_lpm");
}

void loop() {
  static uint32_t tCtl = 0, t100 = 0, t200 = 0, t1000 = 0, seenDisc = 0;
  uint32_t now = millis();
  esp_task_wdt_reset();

  // Bluetooth input.
  Msg m;
  while (xQueueReceive(rxQ, &m, 0) == pdTRUE) {
    if (m.kind == 1 && m.len >= 1 && m.d[0] == 10) {
      // op 10, ring test colour (bench only, unlocked): 10,r,g,b = show that colour; 10 alone = back to normal.
      ringTest = FW_BENCH_ONLY && unlocked && m.len >= 4;
      if (ringTest) memcpy(ringTestRgb, m.d + 1, 3);
      Serial.printf("# ring test %s\n", ringTest ? "on" : "off");
      panelDirty = true;
    } else if (m.kind == 1 && m.len >= 3 && m.d[0] == 11) setTrim(get16(m.d, 1));   // op 11: measured mV
    else if (m.kind == 1 && m.len >= 1) handleCommand(m.d[0], m.len >= 2 ? m.d[1] : 0);
    else if (m.kind == 2) handleSettings(m.d, m.len);
    else if (m.kind == 3) handleBatteryWrite(m.d, m.len);
  }
  // Disconnect: never leave the fan in manual (it could be at 0 %).
  if (disconnects != seenDisc) {
    seenDisc = disconnects;
    if (server->getConnectedCount() == 0 && manual) {
      manual = false;
      Serial.println("# disconnected: manual duty dropped, back to level");
    }
    if (server->getConnectedCount() == 0 && ringTest) { ringTest = false; panelDirty = true; }   // alarms show again
  }
  if (bootHold && (int32_t)(now - fullUntil) >= 0) bootHold = false;   // -> the saved level

  // Firmware update: restart into the new image 1 s after it's installed
  // (time for the app to hear "installed"). The reset leaves the fan at full.
  if (otaInstalled && !otaRestartAt) {
    const esp_partition_t* next = esp_ota_get_boot_partition();
    prefs.putULong("otaPart", next ? next->address : 0);
    prefs.putUChar("otaTry", 1);
    otaRestartAt = now ? now : 1;
  }
  if (otaRestartAt && now - otaRestartAt >= 1000) {
    Serial.println("# restarting into the new firmware");
    Serial.flush();
    writeFan(100);
    esp_restart();
  }
  if (otaTrial && now >= OTA_OK_MS) {
    otaTrial = false;
    prefs.remove("otaTry"); prefs.remove("otaPart");
    esp_ota_mark_app_valid_cancel_rollback();   // for a bootloader with rollback on
    Serial.println("# new firmware ran 20 s: kept");
  }
  if (calBootHeld && !btnStable) {
    calBootHeld = false;
    if (now < CAL_BOOT_MS) { calEnter(); unlocked = true;
                             Serial.println("# manual duty and Bluetooth updates unlocked until power-off"); }
  } else if (calBootHeld && now >= CAL_BOOT_MS) {
    calBootHeld = false;
    Serial.println("# button still down 10 s after power-on: ignored (stuck?), normal start");
  }

  // The blower is stopped between bag runs and a calibration needs the app. With
  // no phone, the button was held by accident (maybe by the wearer) or the phone is gone.
  static uint32_t calPhoneMs = 0, calBusyMs = 0;
  if (!calMode || calState == MODE_CAL_FILL) calPhoneMs = calBusyMs = now;
  else if (server->getConnectedCount() > 0) calPhoneMs = now;
  if (now - calPhoneMs >= CAL_ALONE_MS || now - calBusyMs >= CAL_IDLE_MS) {
    Serial.println("# calibration mode left alone: ending it");
    calPhoneMs = calBusyMs = now;
    handleCommand(12, 0);
  }
  if (calAskAt && now - calAskAt >= CAL_ASK_MS) { calAskAt = 0; calDirty = true; }

  // Ramp, 10 ms tick.
  if (now - tCtl >= 10) {
    float dt = (float)(now - tCtl); tCtl = now;
    float step = RAMP_PCT_PER_MS * min(dt, 50.0f);
    float tgt = targetDuty();
    fanDuty += constrain(tgt - fanDuty, -step, step);
    writeFan(fanDuty);
    if (HW_BUTTON) buttonSample(now);
    ringOutput(now);
    buzzerOutput(now);
  }
  if (now - t100 >= 100) { t100 = now; tachSample(); batterySample(); sdpSample(now); flowControl(); updateAlarms(now); calSample(now); }
  if (calDirty) { calDirty = false; publishCal(); }
  if (now - t200 >= 200) { t200 = now; publishLive(); publishPanel(now, now - t1000 >= 800); panelDirty = false; }
  else if (panelDirty) { panelDirty = false; publishPanel(now, true); }   // button / test colour: show it at once
  if (now - t1000 >= 1000) {
    t1000 = now;
    batteryEstimate(); publishBatt();
    if (sdpFound) Serial.printf("%lu,%d,%u,%.2f,%.1f,%.1f,%.0f,%.0f\n", (unsigned long)now, (int)lroundf(fanDuty), rpm, vbat(), sdpPa, sdpC, flowF, targetFlow());
    else          Serial.printf("%lu,%d,%u,%.2f,,,,\n", (unsigned long)now, (int)lroundf(fanDuty), rpm, vbat());
  }
  delay(1);
}
