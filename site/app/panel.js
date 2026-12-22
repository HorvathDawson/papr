// panel.js: what the unit's screen and ring light show.
// A line-for-line copy of firmware/papr_fw/panel.h, used by the app's demo.
// A real unit sends its own screen and ring, so the app shows exactly what
// the unit shows. tools/panel_check compares this file with panel.h in CI.
// Font: 5x7 "glcdfont" from Adafruit GFX (BSD licence, Adafruit Industries).
(function (root) {
const FONT = Uint8Array.from(atob('AAAAAAAAAF8AAAAHAAcAFH8UfxQkKn8qEiMTCGRiNklWIFAACAcDAAAcIkEAAEEiHAAqHH8cKggIPggIAIBwMAAICAgICAAAYGAAIBAIBAI+UUlFPgBCf0AAcklJSUYhQUlNMxgUEn8QJ0VFRTk8SklJMUEhEQkHNklJSTZGSUkpHgAAFAAAAEA0AAAACBQiQRQUFBQUAEEiFAgCAVkJBj5BXVlOfBIREnx/SUlJNj5BQUEif0FBQT5/SUlJQX8JCQkBPkFBUXN/CAgIfwBBf0EAIEBBPwF/CBQiQX9AQEBAfwIcAn9/BAgQfz5BQUE+fwkJCQY+QVEhXn8JGSlGJklJSTIDAX8BAz9AQEA/HyBAIB8/QDhAP2MUCBRjAwR4BANhWUlNQwB/QUFBAgQIECAAQUFBfwQCAQIEQEBAQEAAAwcIACBUVHhAfyhERDg4REREKDhERCh/OFRUVBgACH4JAhikpJx4fwgEBHgARH1AACBAQD0AfxAoRAAAQX9AAHwEeAR4fAgEBHg4REREOPwYJCQYGCQkGPx8CAQECEhUVFQkBAQ/RCQ8QEAgfBwgQCAcPEAwQDxEKBAoREyQkJB8RGRUTEQACDZBAAAAdwAAAEE2CAACAQIEAg=='), (c) => c.charCodeAt(0));
const W = 128, H = 64, FB = W * H / 8;
const AL_ORDER = [4, 7, 5, 0, 1, 3, 2];
const AL_TEXT = ['LOW FLOW', 'FAN MAXED', 'FILTERS SOON', 'BATTERY LOW', 'BATTERY CRITICAL', 'SENSOR FAULT', 'MUTED', 'FAN STALLED'];
const LEVEL_RGB = [[160, 0, 255], [0, 90, 255], [0, 200, 200], [0, 220, 60], [255, 190, 0], [255, 90, 0], [255, 255, 255]];
const RED = [255, 0, 0], PURPLE = [160, 0, 255], OFF = [0, 0, 0];

// pattern 0: solid a · 1: blink a / off, 2 Hz · 2: alternate a / b, 1 Hz
function ring(s) {
  const lv = LEVEL_RGB[s.level <= 6 ? s.level : 6];
  const alarm = (s.alarms & 0xBF) && !s.muteS;
  if (alarm) return { a: RED, b: OFF, pattern: 1 };
  if (s.booting) return { a: LEVEL_RGB[6], b: OFF, pattern: 0 };
  if (s.msg === 2) return { a: PURPLE, b: OFF, pattern: 1 };
  if (s.mode >= 1 && s.mode <= 3) return { a: PURPLE, b: OFF, pattern: 0 };
  if (s.bench && s.level) return { a: lv, b: PURPLE, pattern: 2 };
  return { a: lv, b: OFF, pattern: 0 };
}

function px(fb, x, y, on) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  const m = 0x80 >> (x & 7), i = y * 16 + (x >> 3);
  if (on) fb[i] |= m; else fb[i] &= ~m;
}
function rect(fb, x, y, w, h, on) { for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) px(fb, i, j, on); }
function frame(fb, x, y, w, h) { rect(fb, x, y, w, 1, true); rect(fb, x, y + h - 1, w, 1, true); rect(fb, x, y, 1, h, true); rect(fb, x + w - 1, y, 1, h, true); }
const textW = (t, size) => t.length * 6 * size - size;
function text(fb, x, y, t, size, on) {
  for (const ch of t) {
    let c = ch.charCodeAt(0);
    if (c < 32 || c > 126) c = 63;
    for (let col = 0; col < 5; col++) {
      const bits = FONT[(c - 32) * 5 + col];
      for (let row = 0; row < 8; row++) if (bits >> row & 1) rect(fb, x + col * size, y + row * size, size, size, on);
    }
    x += 6 * size;
  }
}
const centre = (fb, y, t, size, on) => text(fb, Math.trunc((W - textW(t, size)) / 2), y, t, size, on);
function bar(fb, t) { rect(fb, 0, 54, W, 10, true); centre(fb, 55, t, 1, false); }

function draw(s, fb = new Uint8Array(FB)) {
  fb.fill(0);
  let t;
  if (s.booting) t = 'STARTING';
  else if (!s.level) t = `MANUAL ${s.duty}%`;
  else if (s.level >= 6) t = 'MAX';
  else t = `LEVEL ${s.level}`;
  text(fb, 0, 0, t, 1, true);

  frame(fb, 106, 0, 20, 9);
  rect(fb, 126, 2, 2, 5, true);
  const span = 12600 - s.battCritMv;
  let fill = span > 0 ? Math.trunc((s.vbatMv - s.battCritMv) * 16 / span) : 0;
  if (fill < 0) fill = 0;
  if (fill > 16) fill = 16;
  rect(fb, 108, 2, fill, 5, true);
  if (s.runtimeMin === 0xFFFF) t = `${Math.trunc(s.vbatMv / 1000)}.${Math.trunc((s.vbatMv % 1000) / 100)}V`;
  else if (s.runtimeMin < 60) t = `${s.runtimeMin}m`;
  else t = `${Math.trunc(s.runtimeMin / 60)}h${String(s.runtimeMin % 60).padStart(2, '0')}`;
  text(fb, 104 - textW(t, 1), 1, t, 1, true);

  if (s.flowL !== 0xFFFF) {
    t = String(s.flowL);
    const w = textW(t, 3) + 4 + textW('L/min', 1), x = Math.trunc((W - w) / 2);
    text(fb, x, 15, t, 3, true);
    if (!s.calK) text(fb, x + textW(t, 3) + 4, 19, 'est', 1, true);
    text(fb, x + textW(t, 3) + 4, 29, 'L/min', 1, true);
  } else {
    t = String(s.rpm);
    const w = textW(t, 3) + 4 + textW('rpm', 1), x = Math.trunc((W - w) / 2);
    text(fb, x, 15, t, 3, true);
    text(fb, x + textW(t, 3) + 4, 29, 'rpm', 1, true);
  }

  if (s.hasDp) {
    const a = Math.abs(s.dpPa10), sg = s.dpPa10 < 0 ? '-' : '';
    t = s.tempC !== -128 ? `${s.rpm}rpm ${sg}${Math.trunc(a / 10)}.${a % 10}Pa ${s.tempC}C` : `${s.rpm}rpm ${sg}${Math.trunc(a / 10)}.${a % 10}Pa`;
  } else t = `FAN ${s.duty}%`;
  centre(fb, 42, t, 1, true);

  const live = s.alarms & 0xBF;
  if (s.msg === 1) { bar(fb, 'FILTERS RESET'); return fb; }
  if (s.msg === 2) { bar(fb, 'HOLD BUTTON TO CAL'); return fb; }
  if (live && !s.muteS) {
    for (let i = 0; i < 7; i++) if (live >> AL_ORDER[i] & 1) { bar(fb, AL_TEXT[AL_ORDER[i]]); return fb; }
  }
  if (s.muteS) { centre(fb, 55, `MUTED ${s.muteS}s`, 1, true); return fb; }
  if (s.mode >= 1 && s.mode <= 3) { bar(fb, 'CAL - NOT WHILE WORN'); return fb; }
  if (s.bench) bar(fb, 'BENCH - NOT FOR WEAR');
  return fb;
}

root.PAPRPanel = { W, H, FB, ring, draw };
})(typeof window !== 'undefined' ? window : globalThis);
