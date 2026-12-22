// Checks on the flow reading that don't trust the pressure sensor alone.
// Plain C++ with no Arduino calls; run on a computer by tools/fw_sim.
//
// Why: flow comes only from the Δp across the venturi. If the throat (−) side
// leaks to the case, Δp gains the hose's back-pressure, the flow reads high and
// the flow loop slows the fan. So the flow is compared with what the fan can
// deliver at that duty. The limit comes from the bag calibration: clean filters
// and an open hose, so real use with a mask can only be lower at the same duty.
#pragma once
#include <stdint.h>

constexpr float GUARD_MARGIN    = 1.20f;    // over the bag-run flow by this much = not believable
constexpr float GUARD_SMOOTH    = 0.02f;    // per 100 ms (~5 s): the mean over a breath or more
constexpr uint32_t GUARD_SETTLE_MS = 3000;  // fan coming up to speed: follow closely, no verdicts
constexpr uint32_t GUARD_BAD_MS = 5000;     // must last this long
constexpr float LOW_FLOW_ALARM  = 165.0f;   // L/min, mean. 5 under level 1's 170, so holding 170 can't trip it
constexpr float LOW_FLOW_CLEAR  = 168.0f;
constexpr uint32_t LOW_FLOW_MS  = 5000;

// Flow at the three bag-run duties, and the (untrimmed) battery voltage then.
struct FlowCurve { float duty[3], lpm[3], volts; };

inline bool curveOk(const FlowCurve& c) {
  for (int i = 0; i < 3; i++) {
    if (!(c.duty[i] >= 20 && c.duty[i] <= 100 && c.lpm[i] > 5 && c.lpm[i] < 1000)) return false;
    if (i && !(c.duty[i] > c.duty[i - 1] && c.lpm[i] > c.lpm[i - 1])) return false;
  }
  return c.volts >= 0 && c.volts < 30;
}

// Most flow to believe at this duty. A fuller pack than at calibration spins
// the blower faster, so the limit goes up with voltage; it never goes down.
inline float curveLimit(const FlowCurve& c, float duty, float volts) {
  float q;
  if (duty <= c.duty[0])      q = c.lpm[0] * duty / c.duty[0];
  else if (duty >= c.duty[2]) q = c.lpm[2] * duty / c.duty[2];
  else {
    int i = duty < c.duty[1] ? 0 : 1;
    q = c.lpm[i] + (c.lpm[i + 1] - c.lpm[i]) * (duty - c.duty[i]) / (c.duty[i + 1] - c.duty[i]);
  }
  float s = (c.volts > 6 && volts > c.volts) ? volts / c.volts : 1.0f;
  return q * (s > 1.35f ? 1.35f : s) * GUARD_MARGIN;
}

struct FlowGuard {
  bool  running = false;
  uint32_t age = 0;                    // ms since it started
  float flow = 0, duty = 0;            // ~5 s means
  uint32_t highFor = 0, lowFor = 0;    // ms each condition has lasted
  bool  low = false;                   // low-flow alarm

  void reset() { *this = FlowGuard(); }

  // Every 100 ms while the reading is meant to be real flow. curve may be null
  // (no bag calibration yet). Returns true when the reading can't be right.
  bool step(float flowNow, float dutyNow, float volts, const FlowCurve* curve) {
    if (!running) { running = true; flow = flowNow; duty = dutyNow; }
    bool settling = age < GUARD_SETTLE_MS;
    if (settling) age += 100;
    float s = settling ? 0.15f : GUARD_SMOOTH;
    flow += s * (flowNow - flow);
    duty += s * (dutyNow - duty);
    if (settling) return false;
    lowFor = flow < LOW_FLOW_ALARM ? lowFor + 100 : 0;
    if (lowFor >= LOW_FLOW_MS) low = true;
    else if (flow > LOW_FLOW_CLEAR) low = false;
    highFor = curve && flow > curveLimit(*curve, duty, volts) ? highFor + 100 : 0;
    return highFor >= GUARD_BAD_MS;
  }
};
