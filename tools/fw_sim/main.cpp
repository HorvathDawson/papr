// Runs the real papr_fw.ino on a computer against a simple blower, filter and
// venturi model, through the failure cases that matter while it's worn.
// Run: sh tools/fw_sim/run.sh   (needs g++)
//
// The model is fitted to two bag tests only (560 L/min with no filters, 176
// with 75SCP100L combos, both at 100 %). It checks the firmware's logic, not
// real airflow: a pass here doesn't replace the bench tests in the README.
#include "../../firmware/papr_fw/papr_fw.ino"

World W;
std::map<std::string, std::vector<uint8_t>> NVS;

// ---------- air path ----------
constexpr float P_MAX = 1280, FAN_A = 0.8f, SYS_Q2 = (1280 - 0.8f * 560) / (560.0f * 560.0f);
float filterFor(float lpmAtFull) { return (P_MAX - FAN_A * lpmAtFull - SYS_Q2 * lpmAtFull * lpmAtFull) / lpmAtFull; }
struct Air {
  float filter = filterFor(176);   // Pa per L/min
  float hose = 0;                  // Pa of hose + mask back-pressure at 200 L/min
  float leak = 0;                  // share of that the sensor's − side sees (0 sound, 1 tube off)
  float K = 22.7f;                 // the venturi's true K
  float breath = 0;                // ± L/min, 3.5 s breaths
  float volts0 = 12.0f;            // voltage the fan figures are for
  float bag = -1, filled = 0;      // litres: a bag on the hose, or none
  bool tach = true;
  bool moving = true;              // false = the reading is stuck still
  float q = 0, spin = 0;           // true mean flow, fan speed (share of full)
} air;

int fails = 0;
void check(bool ok, const char* what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

void run(float seconds) {
  for (long n = lroundf(seconds * 1000), i = 0; i < n; i++) {
    uint64_t t0 = W.us;
    if (i % 10 == 0) {
      float want = (1 - W.fanPwm / 1024.0f) * W.vbat / air.volts0;
      air.spin += (want - air.spin) * 0.01f / 0.6f;
      float b = air.filter + FAN_A, a = SYS_Q2 + air.hose / 40000.0f;
      float q = (-b + sqrtf(b * b + 4 * a * P_MAX * air.spin * air.spin)) / (2 * a);
      if (air.bag > 0) { if (air.filled >= air.bag) q = 0; air.filled += q / 60 * 0.01f; }
      air.q += (q - air.q) * 0.2f;
      float now = max(0.0f, air.q + air.breath * sinf(2 * M_PI * millis() / 3500.0f));
      W.dp = now * now / (air.K * air.K) + air.leak * air.hose * now * now / 40000.0f;
      if (air.moving) W.dp += (rand() % 2001 - 1000) / 1000.0f * (0.05f + 0.015f * W.dp);   // turbulence and sensor noise
    }
    if (air.tach && air.spin > 0.02f && i % 5 == 0) { tachCount = tachCount + 1; tachLastUs = micros(); }
    loop();
    W.us = t0 + 1000;
  }
}
void op(std::initializer_list<uint8_t> d) { chCmd->phoneWrites(d); }
bool sees(const char* t) { return W.log.find(t) != std::string::npos; }
void state() { printf("       real %.0f L/min, unit thinks %.0f, duty %.0f %%, alarms 0x%02X\n", air.q, flowF, fanDuty, alarms); }

// Each scenario runs in its own process (run.sh), so globals start fresh as after
// a power-on. calibrate() leaves RAM as it would be after saving K.
void boot(bool held = false) {
  W.button = held; setup();
  if (held) { run(1); W.button = false; run(1.5); }
}
bool bagRun(int lv) { air.bag = 50; air.filled = 0; op({1, (uint8_t)lv}); run(110); air.bag = -1; return calState == MODE_CAL_DONE && calIdx < 0 && !calAborted; }
void calibrate() {
  float h = air.hose, br = air.breath; air.hose = air.breath = 0;   // the bag is on the bare hose
  bool ok = bagRun(1) && bagRun(3) && bagRun(5);
  op({3, 0}); run(1); op({12}); air.hose = h; air.breath = br; run(1);
  check(ok && kFromBag && curveSaved, "three bag runs saved a K and the clean-filter flow");
  printf("       K %.2f, flow %.0f / %.0f / %.0f L/min at %.0f / %.0f / %.0f %%\n", kFlow, flowCurve.lpm[0], flowCurve.lpm[1],
         flowCurve.lpm[2], flowCurve.duty[0], flowCurve.duty[1], flowCurve.duty[2]);
}
#define SENSOR (alarms & AL_SENSOR)
#define LOWF   (alarms & AL_LOW_FLOW)

int main(int argc, char** argv) {
  std::string s = argc > 1 ? argv[1] : "";
  printf("%s\n", s.c_str());
  if (s == "healthy") {
    air.filter = filterFor(260); air.hose = 200; air.breath = 25; boot(true); calibrate();
    for (int l = 1; l <= 6; l++) { op({5, (uint8_t)l}); run(40); state(); check(!SENSOR && !LOWF, "no false alarm at this level, breathing"); }
    op({5, 1}); W.vbat = 12.6f; run(60); check(!SENSOR, "no false alarm on a fuller pack");
    air.filter = filterFor(200); run(60); state(); check(!SENSOR && !LOWF, "no false alarm as the filters load up");
  } else if (s == "leak") {
    // The − tube comes off, for several hose + mask back-pressures.
    float h = atof(argv[2]); air.filter = filterFor(atof(argv[3])); air.hose = h; boot(true); calibrate();
    op({5, 1}); run(30); check(!SENSOR, "sound: no fault"); air.leak = argc > 5 ? atof(argv[5]) : 1; run(90); state();
    if (atoi(argv[4])) check(SENSOR && fanDuty > 99, "tube off: fault and full fan");
    else printf("  note not caught: the over-read is inside the 15 %% margin\n");
    if (SENSOR) { op({5, 2}); run(30); check(SENSOR && fanDuty > 99, "still latched after a level change"); }
  } else if (s == "leak-uncalibrated") {
    air.filter = filterFor(260); air.hose = 300; boot(); op({5, 1}); air.leak = 1; run(90); state();
    if (FW_BENCH_ONLY) check(!SENSOR, "test build, KNOWN GAP: no check until a bag calibration is saved");
    else check(!flowCtl && fanDuty > 99, "real build: full fan until a bag calibration is saved");
  } else if (s == "stuck-reading") {
    boot(); op({5, 6}); run(20); check(!SENSOR, "normal reading: no fault"); air.moving = false; run(40); check(SENSOR && fanDuty > 99, "reading stuck still: fault and full fan");
  } else if (s == "missing") {
    W.sensor = false; boot(); op({5, 1}); run(20);
    check(!SENSOR && lroundf(fanDuty) == 40, "never fitted: duty presets, as before");
    W.sensor = true; run(10); check(sdpSeen && !SENSOR, "sensor plugged in: remembered");
  } else if (s == "missing-after") {
    NVS["sdpSeen"] = {1}; W.sensor = false; boot(); op({5, 1}); run(20);
    check(SENSOR && fanDuty > 99, "fitted before, missing at power-on: fault and full fan");
    op({13}); run(1); check(SENSOR, "a phone can't clear that while locked");
    W.sensor = true; run(3); check(SENSOR, "answers again: fault held a few seconds");
    run(15); check(!SENSOR && (flowCtl || !FW_BENCH_ONLY), "then back to the level");
  } else if (s == "missing-forget") {
    NVS["sdpSeen"] = {1}; W.sensor = false; boot(true); op({13}); run(1); op({12}); op({5, 1}); run(5);
    check(!SENSOR && !NVS.count("sdpSeen") && fanDuty < 41, "unlocked: the sensor can be forgotten");
  } else if (s == "low-flow") {
    boot(); op({5, 6}); air.filter = filterFor(60); run(25); state(); check(LOWF, "clogged at Max: low-flow alarm");
    air.filter = filterFor(260); run(30); check(!LOWF, "clears when the flow is back");
  } else if (s == "low-flow-breathing") {
    air.filter = filterFor(158); air.breath = 30; boot(); op({5, 1}); run(30); state(); check(LOWF, "158 average, breathing +-30: alarm");
  } else if (s == "low-flow-sudden") {
    air.filter = filterFor(260); boot(); op({5, 1}); run(30); check(!LOWF, "holding 170: no alarm");
    air.filter = filterFor(40); float t = 0; while (!LOWF && t < 60) { run(0.5f); t += 0.5f; }
    printf("       alarm after %.1f s\n", t); check(t <= 12, "sudden blockage: alarm within 12 s");
  } else if (s == "locked") {
    boot(); op({5, 3}); run(5); op({6, 0}); run(5); check(!manual && fanDuty >= 25, "manual 0 % refused");
    op({10, 0, 0, 0}); run(1); check(!ringTest, "test colour refused");
    kFlow = 20; op({3, 1}); run(1); check(kFlow == 20, "forgetting the calibration refused");
    chOta->phoneWrites({1, 0, 0, 16, 0}); check(otaState == OTA_ERR && otaErr == OE_LOCKED && !Update.isRunning(), "update refused, error 9");
    chOta->phoneWrites({3}); check(!otaInstalled, "nothing installed");
    op({5, 2}); run(1); check(level == 2, "levels still work");
  } else if (s == "unlocked") {
    boot(true); check(calMode && unlocked, "button held at power-on: calibration mode, unlocked");
    op({12}); run(1); op({6, 0}); run(5); check(manual && fanDuty < 1, "manual duty works");
    server->n = 0; disconnects = disconnects + 1; run(5); check(!manual && fanDuty >= 25, "link lost: back to the level");
    chOta->phoneWrites({1, 0, 0, 16, 0}); check(otaState == OTA_RX, "update accepted");
  } else if (s == "cal-alone") {
    boot(true); run(30); check(calMode && fanDuty < 1, "calibration mode: blower stopped");
    server->n = 1; run(200); check(calMode, "stays while a phone is connected");
    server->n = 0; run(130); check(!calMode && fanDuty > 20, "no phone for 2 min: the fan runs again");
  } else if (s == "cal-app") {   // the app's guide: ask, hold, then a press per run
    auto press = [](float sec) { W.button = true; run(sec); W.button = false; run(0.3f); };
    air.filter = filterFor(260); boot(); server->n = 1; op({5, 2}); run(20);
    press(3.5f); check(!calMode, "holding the button alone doesn't stop the fan");
    op({14}); run(5); check(!calMode && fanDuty > 20, "asking alone doesn't stop the fan"); run(30); press(3.5f); check(!calMode, "asked more than 30 s ago: too late");
    W.button = true; run(5); op({14}); run(5); check(!calMode, "a button already down doesn't count"); W.button = false; run(0.3f);
    op({14}); run(1); press(3.5f); check(calMode && !unlocked, "asked, then held: calibration mode, bench controls still locked");
    air.bag = 45;
    for (int i = 0; i < 3; i++) { air.filled = 0; press(0.2f); check(calState == MODE_CAL_FILL && calIdx == i, "a press starts the next run"); run(100); }
    check(calStatus == 1 && calNext() == 3, "three runs into a 45 L bag agree (bag set to 50, so K is 50/45 high)");
    check(fabsf(calRuns[0].k / (air.K * 50 / 45) - 1) < 0.02f, "K is right for the volume entered");
    air.bag = 40; air.filled = 0; op({1, 3}); run(100); check(calStatus == 2 && calNext() == 1, "one bad run: asks for that one again");
    air.bag = 45; air.filled = 0; press(0.2f); run(100); check(calStatus == 1, "redone: they agree");
    air.filled = 0; op({1, 3}); run(5); op({1, 255}); run(1); check(calState != MODE_CAL_FILL && calNext() == 1, "stopped from the app: that run is next");
    op({1, 255}); run(1); check(calState != MODE_CAL_FILL, "a late stop starts nothing"); air.filled = 0; press(0.2f); run(100);
    air.bag = 8; air.filled = 0; op({1, 5}); run(30); check(calWhy == CR_FAST && calNext() == 2, "bag full too fast: run refused, with the reason");
    air.bag = 45; air.filled = 0; press(0.2f); run(100); op({3, 0}); op({12}); run(5); check(curveSaved && !calMode && fanDuty > 20, "saved, and the fan runs again");
    op({14}); run(1); press(3.5f); run(590); check(calMode, "phone connected: stays 10 min"); run(20); check(!calMode && fanDuty > 20, "then the fan runs again");
    W.sensor = false; run(3); op({14}); run(1); press(3.5f); check(!calMode && calWhy == CR_SENSOR, "not with a sensor fault");
  } else if (s == "stuck-button") {
    W.button = true; setup(); run(15); check(!calMode && !unlocked, "button stuck down at power-on: stays locked, fan runs");
  } else if (s == "sensor-lost") {
    air.filter = filterFor(260); boot(); op({5, 1}); run(20); W.sensor = false; run(3); check(SENSOR && fanDuty > 99, "sensor lost while running: full fan");
  } else if (s == "real") {   // built with FW_BENCH_ONLY 0
    air.filter = filterFor(260); boot(true); op({12}); run(1); op({5, 2}); run(20);
    check(!FW_BENCH_ONLY && !shownAlarms() && !W.beeps && curMode() == MODE_RUN, "no alarm, no sound");
    op({6, 0}); run(3); check(!manual, "no manual duty, even unlocked");
    std::vector<uint8_t> st = chSet->v; check(st[26] & 1, "app told alarms are on");
    st[26] = 0; chSet->phoneWrites(st); run(1); check(chSet->v[26] & 1, "a phone can't turn alarms off");
    air.tach = false; run(5); uint32_t b = W.beeps; run(4);
    check(shownAlarms() & AL_STALL && W.beeps - b >= 9, "stall: fast beeps");
    W.button = true; run(0.2f); W.button = false; run(0.5f); b = W.beeps; run(5); check(W.beeps == b && !W.buzzer, "button press mutes");
    W.sensor = false; run(4); check(W.beeps > b, "a new alarm ends the mute");
    W.sensor = true; air.tach = true; run(10); b = W.beeps; run(5); check(W.beeps == b && !W.buzzer, "alarms over: quiet, pin low");
    W.vbat = 10.6f; run(60); b = W.beeps; run(20); printf("       %u chirps in 20 s, alarms 0x%02X\n", W.beeps - b, alarms);
    check((alarms & AL_BATT_LOW) && W.beeps - b >= 3 && W.beeps - b <= 5, "low battery: a chirp every 5 s");
  } else if (s == "test-silent") {
    boot(); cfg.flags = FLAG_ALARMS; air.tach = false; run(5); W.sensor = false; W.vbat = 9.5f; run(20);
    check(FW_BENCH_ONLY && shownAlarms() && !W.beeps && fanDuty > 99, "test build: alarms and full fan, but never a sound");
  } else { printf("no such scenario\n"); return 2; }
  return fails ? 1 : 0;
}
