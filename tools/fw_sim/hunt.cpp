// Fault hunt: thousands of random units, wearers and faults against the real
// papr_fw.ino, looking for low airflow with no alarm and for false alarms.
// Run: sh tools/fw_sim/hunt.sh [cases per fault] [first seed]
//
// "Real" here is the model's flow at the mask. The fan and filter model is
// fitted to two bag tests only, so the shares it prints rank the firmware's
// weak spots; they are not failure rates of a real unit.
#include <sys/wait.h>
#include <unistd.h>
#include <fstream>
#include "../../firmware/papr_fw/papr_fw.ino"
World W;
std::map<std::string, std::vector<uint8_t>> NVS;

// ---------- random numbers ----------
uint64_t rs = 1;
float U() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (rs >> 40) / 16777216.0f; }
float R(float a, float b) { return a + (b - a) * U(); }
int   I(int a, int b) { return a + (int)(U() * (b - a + 1)); }
float N() { return (U() + U() + U() + U() - 2) * 1.732f; }   // about normal, sd 1

// ---------- plant ----------
constexpr float P_MAX = 1280, FAN_A = 0.8f, SYS_Q2 = (1280 - 0.8f * 560) / (560.0f * 560.0f);
float filterFor(float q) { return (P_MAX - FAN_A * q - SYS_Q2 * q * q) / q; }
float steady(float s, float filt, float hose, float pmax) {   // L/min at fan speed s
  float b = filt + FAN_A * s, a = SYS_Q2 + hose / 40000;
  return (-b + sqrtf(b * b + 4 * a * pmax * s * s)) / (2 * a);
}
enum Fault { NONE, LEAK_MINUS, LEAK_PLUS, TUBE_BLOCKED, TUBE_BOTH_OFF, TUBES_SWAPPED, SENS_OFFSET, SENS_GAIN, SENS_LOST, SENS_FLAKY,
             CLOG, HOSE_KINK, FILTER_OUT, FAN_WEAK, FAN_STUCK, TACH_OFF, TACH_NOISE_STUCK, PWM_OPEN, PWM_STUCK, BATT_FLAT, BATT_SENSE_OFF,
             VENTURI_DIRT, NFAULT };
const char* FN[] = {"none", "- tube leak", "+ tube leak", "tube pinched/iced (reading frozen)", "both tubes off", "tubes swapped", "sensor offset drift", "sensor gain drift",
  "sensor lost", "sensor flaky", "filters clogging", "hose kinked", "filter left out/leaking", "fan weak", "fan stuck", "tach wire off", "fan stuck + tach noise", "fan control wire off",
  "fan control shorted (fan stops)", "battery running flat", "battery sense wire off", "dirt in the venturi"};
struct F { Fault f = NONE; float at = 0, ramp = 0, size = 0; };
float amount(const F& f, float t) { return t < f.at ? 0 : f.ramp <= 0 ? 1 : min(1.0f, (t - f.at) / f.ramp); }

struct Result { uint8_t used, missLow, lazy, falseAl, crashed; float worst, tMiss, alarmDelay, shown, duty, cleanQ, hose, breath, Kerr; int level; uint8_t alarmsEver; F f[3]; int nf; bool calibrated; float realMean; };

// One wearer, one unit, up to three faults, in its own process.
// CHAOS=1: also restarts, stray phone writes, button presses and lost saved
// settings. CHAOS=2: saved settings full of garbage too, which the ESP32's own
// checksums should prevent: for crashes, not airflow. boot counts the power-ons; saved settings carry over between them.
int chaos = 0, bootNo = 0;
void poke() {   // one stray action
  auto bytes = [](int n) { std::vector<uint8_t> v(n); for (auto& b : v) b = I(0, 255); return v; };
  switch (I(0, 9)) {
    case 0: case 1: chCmd->phoneWrites({(uint8_t)I(0, 14), (uint8_t)(U() < 0.7f ? I(0, 6) : I(0, 255))}); break;
    case 2: chCmd->phoneWrites(bytes(I(0, 20))); break;
    case 3: chCmd->phoneWrites({11, (uint8_t)I(0, 255), (uint8_t)I(30, 60)}); break;
    case 4: { auto v = chSet->v; if (v.size()) for (int k = I(1, 4); k--;) v[I(0, v.size() - 1)] = I(0, 255); chSet->phoneWrites(v); break; }
    case 5: chSet->phoneWrites(bytes(I(0, 40))); break;
    case 6: chBatt->phoneWrites(bytes(I(0, 4))); break;
    case 7: chOta->phoneWrites(bytes(I(0, 40))); break;
    case 8: if (server->n) { server->n = 0; disconnects = disconnects + 1; } else server->n = 1; break;
    case 9: W.button = !W.button; break;
  }
}

Result runCase(uint64_t seed, Fault want, int nf, bool calibrated, float len) {
  rs = seed * 0x9E3779B97F4A7C15ull + 12345; for (int i = 0; i < 8; i++) U();
  Result r{}; r.used = 1; r.calibrated = calibrated;
  // unit
  float cleanQ = r.cleanQ = R(205, 420), filt0 = filterFor(cleanQ), K = R(15, 32), kErr = r.Kerr = 1 + 0.02f * N();
  float ocv = R(11.3f, 12.6f), pack = R(0.08f, 0.2f), vcal = R(10.8f, 12.3f), vb = R(-0.05f, 0.05f);
  float tau = R(0.4f, 1.0f), vexp = R(0.8f, 1.1f);   // how strongly speed follows voltage
  float gain0 = 1 + 0.01f * N(), off0 = 0.1f * N(), turb = R(0.005f, 0.04f);
  // wearer
  float hose = r.hose = R(30, 300), breath = r.breath = U() < 0.2f ? R(60, 150) : R(0, 60), period = R(1.8f, 5.0f), duty01 = R(0.35f, 0.5f);
  W.airC = R(-10, 45);
  // faults
  F f[3]; r.nf = nf;
  for (int i = 0; i < nf; i++) {
    f[i].f = i == 0 ? want : (Fault)I(1, NFAULT - 1);
    bool atBoot = U() < 0.25f;   // there when it was switched on, or after a restart
    f[i].at = atBoot ? 0 : R(20, 60); f[i].ramp = atBoot || U() < 0.5f ? 0 : R(5, len * 0.6f); f[i].size = U();
    r.f[i] = f[i];
  }
  // what a bag calibration would have saved (checked against real bag runs in main.cpp)
  if (calibrated) {
    float k = K * kErr; NVS["kflow"].resize(4); memcpy(NVS["kflow"].data(), &k, 4);
    FlowCurve c{}; c.volts = vcal;
    for (int i = 0; i < 3; i++) { c.duty[i] = i == 0 ? 40 : i == 1 ? 70 : 95; c.lpm[i] = kErr * steady(c.duty[i] / 100 * powf(vcal / 12, vexp), filt0, 0, P_MAX) * (1 + 0.01f * N()); }
    NVS["kcurve"].resize(sizeof c); memcpy(NVS["kcurve"].data(), &c, sizeof c);
  } else K = 22.7f * R(0.95f, 1.05f);
  uint8_t lv = r.level = I(1, 6); NVS["lvl"] = {lv}; NVS["sdpSeen"] = {1};
  if (bootNo) for (int i = 0; i < nf; i++) f[i].at = f[i].ramp = 0;   // still there after the restart
  if (chaos) {
    rs += bootNo * 0x9E3779B97F4A7C15ull; for (int i = 0; i < 8; i++) U();
    std::ifstream in("nvs." + std::to_string(getppid())); size_t kl, vl;
    if (bootNo && in) { NVS.clear(); while (in >> kl >> vl) { in.get(); std::string k(kl, 0), v(vl, 0); in.read(&k[0], kl); in.read(&v[0], vl); NVS[k].assign(v.begin(), v.end()); } }
    if (U() < 0.1f) for (auto e = NVS.begin(); e != NVS.end();) e = U() < 0.4f ? NVS.erase(e) : std::next(e);
    if (chaos == 2 && U() < 0.5f) for (auto& e : NVS) if (U() < 0.4f) { if (U() < 0.3f) e.second.resize(I(1, 40)); for (auto& b : e.second) if (U() < 0.5f) b = I(0, 255); }
    W.button = U() < 0.3f;
  }
  float nextPoke = R(0.1f, 12), quietMs = 0;
  W.vbat = ocv; setup();
  float spin = 0, q = 0, mean10 = 200, frozen = 0, soc = 1, tachPh = 0; bool haveFrozen = false;
  float lowFor = 0, lazyFor = 0, alarmAt = -1, needAt = -1; r.worst = 999;
  uint32_t urgent = AL_LOW_FLOW | AL_SENSOR | AL_STALL | AL_BATT_CRIT;
  for (long i = 0, n = (long)(len * 1000); i < n; i++) {
    uint64_t t0 = W.us;
    if (i % 10 == 0) {
      float t = i / 1000.0f, dtc = 0.01f;
      if (chaos && t < len * 0.7f && t >= nextPoke) { poke(); nextPoke = t + (U() < 0.3f ? 0.05f : R(0.2f, 8)); }
      float leakM = 0, leakP = 0, off = off0, g = gain0, filt = filt0, hs = hose, weak = 1, kk = K; bool stuck = false, tach = true, noise = false, pwmOpen = false, pwmStuck = false, froze = false, swapped = false, bothOff = false, lost = false, flaky = false, senseOff = false; float drain = 0, unf = 0;
      for (int j = 0; j < nf; j++) {
        float a = amount(f[j], t), s = f[j].size; if (a <= 0) continue;
        switch (f[j].f) {
          case LEAK_MINUS: leakM = a * (0.05f + 0.95f * s); break;
          case LEAK_PLUS: leakP = a * (0.05f + 0.95f * s); break;
          case TUBE_BLOCKED: froze = t >= f[j].at; break;
          case TUBE_BOTH_OFF: bothOff = true; break;
          case TUBES_SWAPPED: swapped = true; break;
          case SENS_OFFSET: off += a * (s - 0.5f) * 60; break;
          case SENS_GAIN: g *= 1 + a * (s - 0.4f); break;
          case SENS_LOST: lost = true; break;
          case SENS_FLAKY: flaky = true; break;
          case CLOG: filt *= 1 + a * s * 4; break;
          case HOSE_KINK: hs += a * s * s * 8000; break;
          case FILTER_OUT: filt *= 1 - a * (0.2f + 0.75f * s); unf = 1; break;
          case FAN_WEAK: weak = 1 - a * 0.7f * s; break;
          case FAN_STUCK: stuck = true; break;
          case TACH_OFF: tach = false; break;
          case TACH_NOISE_STUCK: stuck = noise = true; break;
          case PWM_OPEN: pwmOpen = true; break;
          case PWM_STUCK: pwmStuck = true; break;
          case BATT_FLAT: drain = a * (1.0f + 2.5f * s); break;
          case BATT_SENSE_OFF: senseOff = true; break;
          case VENTURI_DIRT: kk = K * (1 - a * 0.35f * s); break;
          default: break;
        }
      }
      float cmd = pwmOpen ? 1 : pwmStuck ? 0 : 1 - W.fanPwm / 1024.0f;
      float amps = 3.4f * spin * spin, v = max(0.0f, ocv - drain - 0.02f * t / len - amps * pack);
      W.vbat = senseOff ? 0 : v * (1 + vb * 0.2f) + 0.02f * N();
      float sWant = stuck ? 0 : cmd * weak * powf(max(v, 0.1f) / 12, vexp);
      spin += (sWant - spin) * dtc / tau;
      q += (steady(max(spin, 0.0f), filt, hs, P_MAX) - q) * 0.2f;
      float ph = fmodf(t, period) / period, br = ph < duty01 ? sinf(M_PI * ph / duty01) : -sinf(M_PI * (ph - duty01) / (1 - duty01)) * duty01 / (1 - duty01);
      float now = max(0.0f, q + breath * br * min(1.0f, q / 100));
      float temp = 293.15f / (W.airC + 273.15f);
      float back = hs * now * now / 40000;
      float dp = now * now / (kk * kk) / temp;
      float x = swapped ? -dp : dp;
      x += leakM * back - leakP * (back + dp) ;
      if (bothOff) x = 0;
      x *= 1 + turb * N();   // turbulence, which a blocked tube also keeps out
      if (froze) { if (!haveFrozen) { frozen = x; haveFrozen = true; } x = frozen; }
      x = x * g + off + 0.05f * N();
      W.dp = x; W.sensor = !lost; W.garble = flaky && U() < 0.5f * f[0].size + 0.3f;
      tachPh += spin * 228 * dtc;   // 2 pulses a turn at 6,850 rpm
      if ((tach && tachPh >= 1) || (noise && U() < 0.3f)) { tachPh -= floorf(tachPh); tachISR(); }
      // what reaches the wearer
      mean10 += (q - mean10) * dtc / 5;
      if (t > 15) {
        r.worst = min(r.worst, mean10);
        bool low = mean10 < 150;
        if (low && needAt < 0) needAt = t;
        if (alarms & urgent && alarmAt < 0) alarmAt = t;
        static bool wasCal = false;
        if (calMode != wasCal) { wasCal = calMode; lowFor = lazyFor = 0; }
        bool bagRun = calMode && server->n > 0;   // a phone is connected and shows calibration mode
        lowFor = low && !bagRun && !(alarms & urgent) ? lowFor + dtc : 0;
        // an urgent alarm must be heard within 32 s even if someone muted it
        quietMs = chaos && (alarms & urgent) && !W.buzzer && !muteUntil ? quietMs + dtc : 0;
        if (quietMs > 1) r.crashed = 3;
        if (lowFor > (calMode ? 130 : 30) && !r.missLow) { r.missLow = 1; r.tMiss = t; r.shown = flowF; r.duty = fanDuty; r.realMean = mean10; }
        lazyFor = low && !calMode && fanDuty < 99 && !(alarms & urgent) ? lazyFor + dtc : 0;
        if (lazyFor > 30) r.lazy = 1;
        if (nf == 0 && mean10 > 175 && (alarms & (AL_LOW_FLOW | AL_SENSOR | AL_STALL)) ) { if (!r.falseAl) { r.tMiss = t; r.shown = flowF; r.duty = fanDuty; r.realMean = mean10; } r.falseAl = 1; }
        r.alarmsEver |= alarms;
      }
      if (!(fanDuty >= 0 && fanDuty <= 100) || flowF != flowF) r.crashed = 2;
    }
    loop();
    W.us = t0 + 1000;
  }
  if (chaos) { std::ofstream o("nvs." + std::to_string(getppid())); for (auto& e : NVS) { o << e.first.size() << ' ' << e.second.size() << ' '; o.write(e.first.data(), e.first.size()); o.write((char*)e.second.data(), e.second.size()); } }
  r.alarmDelay = needAt >= 0 && alarmAt >= 0 ? alarmAt - needAt : -1;
  return r;
}

Result forked(uint64_t seed, Fault f, int nf, bool cal, float len) {
  int p[2]; if (pipe(p)) exit(9);
  pid_t c = fork();
  if (!c) { close(p[0]); Result r = runCase(seed, f, nf, cal, len); if (write(p[1], &r, sizeof r) != sizeof r) _exit(8); _exit(0); }
  close(p[1]); Result r{}; bool got = read(p[0], &r, sizeof r) == sizeof r; close(p[0]);
  int st; waitpid(c, &st, 0); if (!got || st) { r.crashed = 1; }
  return r;
}
int main(int argc, char** argv) {
  chaos = getenv("CHAOS") ? atoi(getenv("CHAOS")) : 0;
  int n = argc > 1 ? atoi(argv[1]) : 200; bool bad = false; uint64_t s0 = argc > 2 ? atoll(argv[2]) : 1; int nf = argc > 3 ? atoi(argv[3]) : 1;
  bool cal = argc > 4 ? atoi(argv[4]) : 1; int part = argc > 5 ? atoi(argv[5]) : 0, parts = argc > 6 ? atoi(argv[6]) : 1; int verbose = argc > 7 ? atoi(argv[7]) : 0;
  for (int f = nf ? 1 : 0; f < (nf ? (int)NFAULT : 1); f++) {
    if ((nf && f % parts != part)) continue;
    int miss = 0, lazy = 0, fa = 0, cr = 0, need = 0, late = 0; float worst = 999, maxDelay = 0;
    for (int i = 0; i < n; i++) {
      if (!nf && i % parts != part) continue;
      Result r{};
      for (bootNo = 0; bootNo < (chaos ? 3 : 1); bootNo++) {   // keep the first bad power-on
        Result b = forked(s0 + i + f * 1000003ull, (Fault)f, nf, cal, 180);
        if (!bootNo || b.missLow || b.crashed || (chaos && r.used == 0)) r = b;
        if (b.missLow || b.crashed) break;
      }
      if (chaos) unlink(("nvs." + std::to_string(getpid())).c_str());
      miss += r.missLow; lazy += r.lazy; fa += r.falseAl; cr += !!r.crashed; if (r.worst < 150) need++;
      if (r.missLow) worst = min(worst, r.realMean);
      if (r.alarmDelay > maxDelay) maxDelay = r.alarmDelay; if (r.alarmDelay > 20) late++;
      if (verbose && (r.missLow || r.falseAl || r.crashed)) {
        printf("  #%llu lv%d clean %.0f hose %.0f br %.0f Kerr %.3f | t %.0f real %.0f shown %.0f duty %.0f al %02X |", (unsigned long long)(s0 + i), r.level, r.cleanQ, r.hose, r.breath, r.Kerr, r.tMiss, r.realMean, r.shown, r.duty, r.alarmsEver);
        if (r.crashed) printf(" CRASH %d", r.crashed);
        for (int j = 0; j < r.nf; j++) printf(" %s@%.0f/%.0f x%.2f", FN[r.f[j].f], r.f[j].at, r.f[j].ramp, r.f[j].size); puts("");
      }
    }
    bad |= cr || (!nf && (miss || (fa && !chaos)));   // chaos can lose the saved calibration, so its flow may read low
    printf("%-36s n %5d  low flow %5d  NO ALARM %4d (worst %3.0f, fan not at full %4d)  late>20s %3d max %3.0f  false %3d  crash %d\n", FN[f], nf ? n : n / parts, need, miss, miss ? worst : 0, lazy, late, maxDelay, fa, cr);
    fflush(stdout);
  }
  return bad;
}
