// Checks that the app's panel.js draws exactly what the firmware's panel.h
// draws: same ring colours and the same screen, pixel for pixel.
// Run: node tools/panel_check/check.js   (needs g++)
const { execFileSync } = require('child_process');
const fs = require('fs'), path = require('path'), os = require('os');
const here = __dirname;
require(path.join(here, '../../site/app/panel.js'));
const P = globalThis.PAPRPanel;

const keys = ['level', 'booting', 'duty', 'rpm', 'vbatMv', 'battCritMv', 'alarms', 'mode', 'bench', 'hasDp', 'dpPa10', 'tempC', 'muteS', 'msg', 'flowL', 'calK', 'runtimeMin'];
const base = { level: 3, booting: 0, duty: 70, rpm: 5432, vbatMv: 12410, battCritMv: 10200, alarms: 0, mode: 4, bench: 1, hasDp: 0, dpPa10: 0, tempC: -128, muteS: 0, msg: 0, flowL: 0xFFFF, calK: 0, runtimeMin: 0xFFFF };
const cases = [{}, { booting: 1, level: 6, duty: 100 }, { level: 0, duty: 0, rpm: 0 }, { level: 6 }, { level: 1, rpm: 980 },
  { hasDp: 1, dpPa10: 1936, tempC: 22, flowL: 314 }, { hasDp: 1, dpPa10: -57, tempC: -128, flowL: 0 }, { hasDp: 1, dpPa10: 5, tempC: -5, flowL: 16 },
  { hasDp: 1, dpPa10: 723, tempC: 23, flowL: 193, rpm: 65535 }, { hasDp: 1, dpPa10: 723, tempC: 23, flowL: 1234, alarms: 0x80 },
  { alarms: 0x80 }, { alarms: 0x18, vbatMv: 10100 }, { alarms: 0x20 | 0x08 }, { alarms: 0x80 | 0x40, muteS: 27 },
  { muteS: 9 }, { msg: 1 }, { msg: 1, alarms: 0x80 }, { msg: 2 }, { msg: 2, alarms: 0x80 }, { msg: 2, bench: 0, mode: 0 }, { mode: 2, bench: 0 }, { mode: 0, bench: 0, level: 4 },
  { vbatMv: 13000 }, { vbatMv: 9000 }, { rpm: 65535 }, { alarms: 0x04, bench: 0, mode: 0 }];
cases.push({ runtimeMin: 0 }, { runtimeMin: 59 }, { runtimeMin: 60 }, { runtimeMin: 130 }, { runtimeMin: 5999 },
  { hasDp: 1, dpPa10: 723, tempC: 23, flowL: 201, calK: 1, runtimeMin: 187 }, { mode: 1, bench: 1, level: 3, duty: 0, rpm: 0, hasDp: 1, dpPa10: 0, tempC: 21, flowL: 0, calK: 1 });
for (let l = 0; l <= 6; l++) cases.push({ level: l, bench: 0, mode: 0 });
const states = cases.map((c) => ({ ...base, ...c }));

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'panel'));
const exe = path.join(dir, 'panel_check');
execFileSync('g++', ['-std=c++17', '-O1', '-Wall', '-o', exe, path.join(here, 'main.cpp')], { stdio: 'inherit' });
const input = states.map((s) => keys.map((k) => +s[k]).join(' ')).join('\n') + '\n';
const out = execFileSync(exe, { input }).toString().trim().split('\n');

let bad = 0;
states.forEach((s, i) => {
  const r = P.ring(s), fb = P.draw(s);
  const js = `${r.a.join(',')} ${r.b.join(',')} ${r.pattern} ${Buffer.from(fb).toString('hex')}`;
  if (js !== out[i]) { bad++; console.log('MISMATCH', JSON.stringify(cases[i])); }
});
console.log(`${states.length - bad}/${states.length} panel states match the firmware`);
process.exit(bad ? 1 : 0);
