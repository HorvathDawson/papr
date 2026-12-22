# PAPR

A DIY powered air-purifying respirator: 3D-printed parts as Onshape FeatureScripts, ESP32-S3 firmware and a Web Bluetooth phone app. Live at **https://dawsonhorvath.com/papr/**.

> **A personal build, not certified respiratory protection.** The firmware is built in stages; stages 1–4, including the "real" build, must not be relied on while worn.

```
firmware/papr_fw/papr_fw.ino   ESP32-S3 firmware (opens in Arduino IDE as is)
platformio.ini                 firmware build settings, versions pinned
site/index.html                project page        -> dawsonhorvath.com/papr/
site/build/                    build guide, six steps -> dawsonhorvath.com/papr/build/
site/app/index.html            phone app           -> dawsonhorvath.com/papr/app/
site/flash/                    USB flasher         -> dawsonhorvath.com/papr/flash/
cad/featurescripts/            Onshape FeatureScripts for the printed parts (not added yet)
hardware/                      pinout, wiring, parts
worker/, wrangler.jsonc        Cloudflare Worker that serves the site
scripts/board.py               draws the guide's board pictures (site/build/board/)
scripts/build-site.sh          assembles dist/papr/ (site + firmware image)
.github/workflows/build.yml    build firmware + site; deploy; release on tags
```

## How it reaches dawsonhorvath.com

The same way as resume-generator: this repo deploys its own Cloudflare Worker named `papr`, serving `dist/papr/`. The portfolio site's Worker forwards `/papr/*` to it over a service binding (`PAPR`) and has a project card linking to it.

**One-time setup**

1. In Cloudflare, make an API token from the *Edit Cloudflare Workers* template. In this repo, add two secrets under **Settings → Secrets and variables → Actions**: `CLOUDFLARE_API_TOKEN` and `CLOUDFLARE_ACCOUNT_ID`.
2. Push to `main` (or re-run the workflow). It builds the firmware, builds the site and deploys the `papr` Worker. It's then live at `papr.<your-subdomain>.workers.dev/papr/`.
3. Merge the portfolio-website change that adds the `PAPR` binding. **Deploy `papr` first**: the portfolio's deploy fails if the Worker it binds to doesn't exist yet.

Without the secrets, the workflow still builds everything and keeps the result as a downloadable artifact. It just doesn't deploy.

## Uploading firmware

- **Normal updates:** open https://dawsonhorvath.com/papr/flash/ in Chrome or Edge on a computer, plug the DevKit's **UART** port in, and press *Connect and flash*. Leave *Erase device* unticked to keep the settings saved on the unit (the flasher writes bootloader, partition table, otadata and app at their own offsets and skips NVS); tick it for a clean start. Either way the unit boots the new app, even if a Bluetooth update had moved it to the other slot. The image there is always the one built from `main`. After that, updates can also go over Bluetooth from the app (*Settings → Firmware*).
  On Linux your user must be in `dialout` (`sudo usermod -aG dialout $USER`, then log in again).
- **While writing code:** `pio run -e test -t upload` from this repo.
- **Keeping versions:** push a tag (`git tag v0.1.0 && git push --tags`). The workflow attaches both firmwares (`papr-fw-test-v0.1.0.bin`, `papr-fw-real-v0.1.0.bin`) to a GitHub Release, for rollback with esptool or `pio`.
- Flashing with the 12 V on runs the blower at full speed (GPIO12 floats while flashing: the fail-safe).

## Previewing the site locally

```
pio run                      # optional: puts the firmware in the flasher
npm install
npm run preview              # builds dist/papr/ and runs the Worker at localhost:8787/papr/
```
Web Bluetooth and Web Serial work on `localhost`; elsewhere they need https.

## Building yourself

**PlatformIO** (CLI or VS Code):
```
pip install platformio==6.2.0
pio run                      # build both firmwares
pio run -e test -t upload    # flash one over USB (test or real)
pio device monitor           # serial log, 115200
```
Pinned: pioarduino platform 55.03.39 (Arduino-ESP32 core 3.3.9, ESP-IDF 5.5), NimBLE-Arduino 2.6.0.

**Arduino IDE 2:** Boards Manager → *esp32 by Espressif* **3.3.9**. Library Manager → *NimBLE-Arduino* **2.6.0**. Board *ESP32S3 Dev Module*, *USB CDC On Boot: Disabled*, upload through the UART port. Open `firmware/papr_fw/papr_fw.ino`.

If your clone only works on the native USB port, set *USB CDC On Boot: Enabled* (PlatformIO: change `-DARDUINO_USB_CDC_ON_BOOT=0` to `1`) to get the serial log there.

## Stage 1 behaviour

- Boot: fan at **full**, then level 3 after 2 s, unless the app has already sent a fan command (op 5, 6 or 7).
- Levels are duty presets: 1–5 = 40 / 55 / 70 / 85 / 95 %, Max = 100 %. Ramps at no more than 20 % per 100 ms.
- Manual duty (op 6) is allowed: this is bench firmware. **On Bluetooth disconnect, manual duty is dropped and the fan returns to its level**, so a dropped link can never leave it stopped.
- Fan stalled (alarm b7): duty above 20 % and no tach pulse for 2 s. In Stage 1 this only raises the alarm. From Stage 2, in normal mode, it will also force full speed.
- Battery low (b3) and critical (b4) at 10.8 / 10.2 V by default, with 0.2 V hysteresis; both thresholds can be set from the app.
- A task watchdog resets the chip if the main loop hangs for 3 s. A reset releases GPIO12, so the fan goes to full.
- Battery trim, the alarm thresholds, levels, flows, bag volume, alarms on/off and the last level are kept in flash (NVS).
- Serial, 115200: `# …` comment lines (including the reset reason at boot and the reason for each Bluetooth disconnect), then one line per second: `ms,duty,rpm,vbat`.

## Bluetooth protocol (version 1)

Service `7b1a0001-5c2e-4b8e-9b6a-3f1c0d2e9a10`, device name `PAPR`, little-endian, every packet ≤ 20 bytes.

| Char | Props | Layout |
|---|---|---|
| live `…0002` | read, notify 5 Hz, 16 B | u16 flow L/min×10 (0xFFFF = no sensor) · i16 Δp Pa×10 · u16 rpm · u8 duty % · u8 level (1–5, 6 Max, 0 manual) · u16 vbat mV · u8 filter % · u8 alarms · u8 mode · i8 °C · u16 litres filled×10 |
| settings `…0003` | read, write, **16 B** | u16 bag L×10 · u16 level 1…5 (duty % before Stage 5, L/min after) · **u16 battery-low mV · u16 battery-critical mV** |
| command `…0004` | write, 2 B | op, arg (see below) |
| cal `…0005` | read, notify, 18 B | u16 K×100 in use · 3 × (u16 run K×100, u16 run s×10) for levels 1, 3, 5 · u8 status (0 under 3 runs, 1 agree within 3 %, 2 don't) · u8 flags (b0 K from a bag calibration, b1 last run stopped early, b2 calibration mode, b3 unlocked, b4 flow reading not believable, b5 flow limit saved, b7 firmware has the lock) · u8 why the last run stopped or calibration couldn't start (1 sensor, 2 stall, 3 not full in 3 min, 4 K out of range, 5 ring button, 6 app, 7 filled too fast, 8 flow reading not trusted) · u8 b0–1 next run (0–2, 3 none), b4 waiting for the ring button |
| battery `…000A` | read, write, notify 1 Hz, 14 B | u16 vbat mV · u16 vbat mV before trim · u16 trim×10000 · u8 charge % (255 = unknown) · u8 0 · u16 minutes to critical (0xFFFF = unknown) · u16 estimated W×10 · u16 capacity mAh. Write u16 mAh (1000–12000) to set the capacity. |
| info `…0006` | read, 4 B | u8 protocol (1) · u8 hardware bits (b0 button, b1 OLED, b2 buzzer, b3 SDP810) · u8 stage · u8 bench |

Alarm bits: b0 low flow, b1 fan maxed, b2 filters soon, b3 batt low, b4 batt critical, b5 sensor fault, b6 muted, b7 fan stalled.
Modes: 0 running, 1 CAL ready, 2 CAL filling, 3 CAL run done, 4 bench.
Ops: 1 start bag run (1/3/5, 0 next, 255 stop; CAL only) · 2 filters replaced · 3 save K · 4 discard runs · 5 set level 1–6 · 6 manual duty 0–100 (bench only) · 7 leave manual · 8 battery trim (arg = measured V×10 − 100) · 9 button · 10 test colour · 11 battery trim to the millivolt (3 B: 11, u16 measured mV; 0 = reset) · 12 leave calibration mode. 13 forget the pressure sensor (unlocked only). 14 ask to calibrate (arg 1 = cancel). Op 3 arg 0 saves K, arg 1 goes back to the default K (unlocked only). Ops 6 and 10 also need the unit unlocked.

**Additions in Stage 1, all backward compatible:**
- `settings` grew from 12 to 16 bytes (battery thresholds at bytes 12–15). A 12-byte write is still accepted and leaves the thresholds unchanged. A reader that only parses the first 12 bytes is unaffected.
- `live` °C = −128 means "no temperature sensor". Filter % is 0 until Stage 6.
- The SDP810 is read raw from Stage 1 on: the firmware probes I²C 0x25 at boot and every 5 s, sets info **b3** when it answers, and fills Δp and °C in `live`. Flow stays 0xFFFF until Stage 5. The app treats b3 as "show Δp"; flow control, calibration and L/min levels need b3 **and** stage ≥ 5.

**Screen, ring light and button (added Dec 18, backward compatible):**
- `panel` `…0007` read, notify, 10 B: ring colour a (RGB) · ring colour b (RGB) · pattern (0 solid a, 1 blink a/off at 2 Hz, 2 alternate a/b at 1 Hz) · mute seconds left · message (1 = filters reset) · screen frame number. Notified when it changes and once a second.
- `screen` `…0008` and `…0009` read, 512 B each: the 128×64 screen, rows 0–31 then 32–63, 16 bytes per row, MSB = leftmost pixel. Read them again when the frame number changes.
- Op 9 = the button: arg 1 press, arg 2 held 3 s. The ring button on GPIO2 calls the same code from Stage 2.
- What the screen and light show is decided in one place, `firmware/papr_fw/panel.h`. The app draws whatever the unit sends; its demo uses `site/app/panel.js`, a copy that `tools/panel_check` compares with `panel.h` pixel for pixel on every build.
- Ring colours: level 1 blue, 2 cyan, 3 green, 4 yellow, 5 orange, Max white, manual purple. Bench firmware alternates the level colour with purple. Calibration is solid purple. A sounding alarm blinks red. Starting up is white.
- Button: a press mutes a sounding alarm for 30 s, otherwise steps 1 → 2 → 3 → 4 → 5 → Max → 1 (from manual duty it goes back to the level). A 3 s hold means filters replaced (the reset itself comes in Stage 6).

**Stage 2 additions (backward compatible):**
- The ring button on GPIO2 and the ring light on GPIO39–42 are driven (info b0 set, stage 2). The button is debounced 30 ms; released before 3 s = press, held 3 s = long hold (fires while still held). Same code as op 9.
- `panel` grew to 12 B: byte 10 = the real button (0 up, 1 pressed, 2 held 3 s), byte 11 = 1 while a test colour is on. Sent at once when either changes. A reader of the first 10 bytes is unaffected.
- Op 10 = test colour, bench only: write `10, r, g, b` (4 bytes) to show that colour solid; `10` alone hands the ring back to the unit. It overrides alarms (so it still works on USB power with the fan unplugged) and is dropped on Bluetooth disconnect.
- The screen shows the flow estimated from Δp (K 22.7 L/min per √Pa, temperature-corrected, same as the app) big when the SDP810 answers, with rpm, Δp and °C on the line below. The serial log adds an `est_lpm` column.

**Flow control (added Dec 18, backward compatible):**
- While the SDP810 answers, levels 1–5 hold a **flow** instead of a duty preset: a PI loop adjusts the fan duty every 100 ms so the estimated flow (K 22.7, smoothed over ~0.5 s) matches the level. Defaults 170 / 185 / 200 / 215 / 230 L/min. Max is still 100 % with no regulation, and manual duty still overrides on the bench.
- The loop never asks for less than 25 % duty. Without the sensor, levels fall back to the duty presets; a sensor fault sends the fan to full. When the loop starts (sensor found, leaving Max, manual or boot) it starts from the current duty, so there's no jump.
- Until the bag calibration of Stage 5, the flow is only as good as K 22.7, so treat the L/min as approximate.
- **Low flow** (b0): see *Sensor and flow checks* below. While the loop runs, **fan maxed** (b1) at 100 % and still 10 L/min short of the level for 5 s.
- `settings` grew to 26 B: bytes 16–25 = u16 flow for levels 1–5, L/min (170–400, each higher than the last, else the write keeps the old flows). 12- and 16-byte writes still work and leave the flows alone.
- `live` grew to 18 B: bytes 0–1 now carry the estimated flow ×10 while the sensor answers (0xFFFF otherwise), and bytes 16–17 = the flow being held ×10, 0xFFFF when the fan is on a duty preset, Max, manual or full. A reader of the first 16 bytes is unaffected.
- The app shows "holding ≈200 L/min" and the level flows on the buttons, and the *Levels* card lets you change them. The serial log adds a `target_lpm` column (and `est_lpm` is now the smoothed value the loop uses).

**Alarms switch and settings kept in flash (added Dec 18, backward compatible):**
- `settings` grew to 28 B: bytes 26–27 = u16 flags, b0 = alarms on. **Alarms are off by default.** Off, the unit still detects them and sends the bits in `live`, but the ring and screen don't show them and the button only changes level. A sensor fault still runs the fan at full either way. Turn them on from the app's *Battery and alarms* card.
- Everything in `settings` (bag, duty presets, flows, battery thresholds, alarms on/off) and the last level picked are saved in flash (NVS, key `cfg` + `cfgv` version, `lvl`) and come back after a power-off. Boot is still full speed for 2 s, then the saved level. Manual duty is never restored.
- A 12/16/26-byte write still works and leaves the later fields as they are.

**Stall, battery calibration, runtime and bag calibration (added Dec 19, backward compatible):**
- **Fan stalled** (b7, duty above 20 % and no tach pulse for 2 s) now also drives the fan at full until the tach comes back, and the flow loop restarts from there. Manual bench duty is left alone. Like a sensor fault, this happens with alarms on or off.
- **Battery calibration:** the trim accepts 0.5–1.5 (was 0.8–1.2) and op 11 sets it to the millivolt. An M12 pack reading 16–17 V is about 1.37× high, outside the old range, which is what a 33k resistor in place of the divider's 22k gives. Check that resistor (22k = red-red-orange): with 33k the pin sees about 3.1 V at a full 12.6 V pack, at the top of the ADC's range.
- **Runtime estimate:** no current sensor, so power is estimated from fan duty (the San Ace 9BMB12P2K01's maximum 40.8 W, scaled by duty², plus 0.8 W for the electronics; deliberately on the high side, so the runtime errs short). Not from rpm: a starved blower spins faster while drawing less, and the charge from the pack's resting voltage on a 3-cell Li-ion curve, with the sag across ~0.12 Ω added back. Runtime = energy left above the critical warning ÷ power. The screen shows it top right (e.g. `2h10`, or `45m`) in place of the volts once there's a pack; the app shows charge, runtime and watts. Capacity defaults to 4.0 Ah and is set in the app.
- **Bag calibration:** the app's *Settings → Flow calibration* walks through it. Two ways into calibration mode (live mode 1–3, solid purple ring, blower stopped), both needing a hand on the unit: op 14 from the app, then the ring button held 3 s within 30 s (ring blinks purple, the fan runs on until then); or the ring button held at power-on and let go within 10 s, which also unlocks the bench controls. Held longer than 10 s at power-on, the button is ignored as stuck.
  - **Runs:** three, at 60, 75 and 95 % duty (called 1, 3 and 5 in op 1; arg 0 = the next one needed, 255 = stop). A press of the ring button starts the next run or stops the one going. The unit integrates √Δp (temperature-corrected) and stops when Δp drops under 35 % of the run's peak for 1 s. K = bag litres ÷ ∫√Δp dt. A sensor fault, a stall, 3 min without filling, or filling in under 5 s ends a run without a result, and the app says why.
  - **Saving:** three runs within 3 % can be saved (op 3); every flow uses that K from then on, and the screen and app drop "est". If they don't agree, the unit names the one furthest from the middle to redo.
  - **Why three:** in a quick model of filling errors, two runs let through 8–40 times more calibrations that make the flow read over 3 % too high, the unsafe way.
  - **Bag volume:** three runs can't show a wrong volume, and the size on the box can be 15 % off, so the app works it out from the flat bag's width and length and takes 5 % off (the flow then reads low, not high).
  - **Leaving:** op 12, a power cycle, 2 min with no phone, or 10 min without a run. The fan then starts at full for 2 s.
- K, the trim and the capacity are kept in flash (`kflow`, `trim`, `cap`).
- The app now has a **Settings** tab with every setting in one place: alarms on/off, fan levels, battery (calibration, pack size, warnings), flow calibration and filters. The Live tab keeps the readings and bench tools.

**Firmware updates over Bluetooth (added Dec 19, backward compatible):**
- `ota` `…000B` read, write, notify. Read/notify: u8 state (0 idle, 1 receiving, 2 installed and restarting, 3 error) · u8 error (1 too big, 2 couldn't start, 3 out of order, 4 flash write, 5 short, 6 image failed its check, 7 link dropped, 8 the new firmware didn't start and the unit went back, 9 locked) · u32 bytes received · u32 largest image that fits · firmware version, ASCII, the rest (e.g. `stage2-20261219-694b236`).
- Write, each with a response: `1, u32 size` begins · `2, u32 offset, data` is a chunk, in order (the app sends 500 bytes, 180 if the link's MTU is small) · `3` ends: the unit checks the image (ESP header and SHA-256), makes it the boot slot and restarts 1 s later · `4` cancels. Chunks are written to flash as they arrive, so each response means "in flash". A disconnect mid-update cancels it and the old firmware stays.
- The image is the app alone (`firmware.bin`), not the factory image. The site serves it at `flash/firmware/papr-app-test.bin` and `papr-app-real.bin`, with `ota.json` = version, path, size for each. The app's *Settings → Firmware* card compares versions and sends it; *From a file* takes any `firmware.bin`.
- Uses the two app slots in the Arduino partition table (CI checks they're there and the app fits). The fan carries on as it was during the transfer (stopped, in calibration mode); the restart is a reset, so full fan for 2 s, then the saved level. Settings in flash are kept.
- After an update the new firmware is on trial: it's kept once it has run 20 s. If it fails to get there three boots in a row it's dropped and the old firmware boots again (and reports error 8). With a bootloader that has app rollback on, the bootloader does the same after one failed boot.
- `FW_VERSION` comes from `scripts/fw_version.py` (stage, commit date, short sha, test or real), the same string the flasher's manifest shows.
- Firmware from before this needs one USB flash to get the update receiver. Web Bluetooth works in Chrome on Android and on computers, not on iPhone.

**Test and real firmware (added Dec 22):**

| | Test (`FW_BENCH_ONLY` 1) | Real (`FW_BENCH_ONLY` 0) |
|---|---|---|
| Buzzer | never sounds | sounds, if fitted |
| Alarms on the ring and screen | off by default, switch in the app | always on |
| Manual duty, sweep, test colour | yes, once unlocked | no |
| Full fan on a sensor fault or stall | yes | yes |
| Ring light | level colour alternating with purple | level colour |

- One source file, two builds in `platformio.ini`. Pick one on the flasher page or in the app's *Settings → Firmware*. Settings in flash carry over, including the test build's alarm switch.
- Buzzer (GPIO21): low flow, critical battery, sensor fault and stall beep fast (0.2 s on, 0.2 s off). Fan maxed and low battery chirp every 5 s. The ring button mutes for 30 s; a new alarm ends the mute.
- "Real" means the alarms are real. It hasn't passed its bench tests and isn't certified: see the note at the top.

**Sensor and flow checks, and the lock (added Dec 22, backward compatible):**
- **Sensor missing at power-on:** once a unit has seen its SDP810 it remembers (NVS `sdpSeen`). Starting without it is then a sensor fault: b5 and full fan until it answers. On the test firmware, a unit that never had one still uses duty presets. Op 13 makes it forget, for a sensor removed on purpose.
- **Flow that can't be right:** the bag calibration also saves the flow at the three bag-run duties and the battery voltage then (NVS `kcurve`). With clean filters and no mask, that's the most the fan can deliver. If the mean flow is over 1.15× that limit for the duty for 5 s (scaled up on a fuller pack), the reading is wrong: b5 and full fan until power-off. It catches a throat (−) tube that's off or leaking badly, and a filter left out. **It's off until a bag calibration is saved with this firmware**, and it needs redoing after changing filters or the adapter. A small leak stays inside the 1.15× margin and isn't caught.
- **Reading stuck still:** moving air is never steady. If Δp moves less than 0.3 Pa for 20 s while it shows more than 5 Pa, a tube is blocked or the sensor hung: b5 and full fan until power-off. Works without a calibration.
- **Real firmware without a bag calibration:** levels 1–5 run at full fan, because nothing can tell a leaking tube from good flow yet. It costs battery and noise until the three bag runs are saved. A missing sensor is always a fault there. The test firmware still runs the levels.
- **Loose sensor plug:** a sensor fault ends only after 5 s with no failed reading, so an intermittent wire can't flicker it off.
- **Left in calibration mode:** the blower is stopped there. With no phone connected for 2 min (and no bag run going) the unit leaves it and the fan starts again.
- **Low flow** (b0) now runs at every level, Max included, whenever the flow reading is good. It uses a ~5 s mean, so breathing doesn't reset it: under 165 L/min for 5 s (5 under level 1's 170, so holding 170 can't trip it), clears above 168. Not in manual duty or calibration.
- **Lock:** manual duty, the test colour, forgetting K or the sensor, and Bluetooth updates only work after the ring button is held at power-on and let go within 10 s (the calibration-mode hold), until the next power-off. This isn't pairing: any phone in range can still connect, pick levels 1–Max and change settings.
- `tools/fw_sim` runs the real firmware file against a simple fan and venturi model through these cases on every build. It checks the logic, not real airflow.
- `sh tools/fw_sim/hunt.sh [cases per fault] [seed]` runs random units, wearers and faults (one, three at once, and with restarts, stray phone writes and button presses) looking for low airflow with no alarm and for false alarms. CI runs a short one and fails on a crash, or on a false or missed alarm on a healthy unit.

If the SDP810 was found and then gives no good reading for 1 s, that's a sensor fault: alarm b5 and the fan goes to full (manual bench duty still works). Stage 1 ignores ops 1–4. An invalid settings write is not applied, and the app reads the values back to show what the unit kept.

## Bench tests, Stage 1

Run with the battery connected, filters fitted, the blower on the bench. Keep a meter on the battery.

1. **Boot to full:** switch on. The fan starts at full and drops to level 3 about 2 s later. Serial shows `# PAPR Stage 1 …` then 1 line/s.
2. **Connect:** app → *Connect* → *PAPR*. Within 1 s RPM, duty and battery appear and update 5 times a second (watch the chart scroll). The orange bench banner shows.
3. **Levels:** tap 1, 2, 3, 4, 5, Max. Each one is audible, and RPM settles within 3 s.
4. **Manual 0 %:** unlock first (hold the ring button at power-on, let go within 10 s, then *Quit* under *Flow calibration*). Drag the slider to 0 and let go. **Write down whether the blower stops or idles, and the RPM.** Then 100 %: RPM should match Max. *Back to levels* returns to the level.
5. **Stall:** at level 3, unplug the tach (yellow) wire. *Fan stalled – no tach signal* appears within 2 s. Plug it back in and the alarm clears.
6. **App closed:** set level 4, close Chrome (or turn Bluetooth off). The fan stays at level 4. Repeat from manual 30 %: the fan goes back to its level, not 30 %.
7. **Reset = full:** press the DevKit's RST button. The fan is at full until the firmware has started, then level 3.
8. **Battery trim:** enter your meter's reading, *Send*. The app's battery figure moves to match within ~1 s and still matches after a power cycle.
9. **Sweep** (unlocked, as in test 4): *Start sweep* (about 70 s), then *Copy CSV*, and paste the CSV back for the Stage 5 fan table, along with your result from test 4. With the pressure sensor fitted, the CSV has a Δp column too.
10. **Pressure sensor** (if plugged in): the app shows Δp, a rough flow and the air temperature. Δp goes up with fan speed. Negative means the two tubes are swapped. Unplug the sensor cable: *Sensor fault* appears within about a second and the fan goes to full; plug it back in and it clears.
11. **Flow levels** (with the sensor): at level 3 the app shows *holding ≈200 L/min* and the flow settles near 200 within a few seconds while the duty moves on its own. Step 1 → 5 and back: each settles without swinging far past. Partly cover the filter inlets: duty rises to keep the flow. Cover them fully: *Fan maxed* within about 5 s. If the flow hunts up and down, send the serial log.
12. **Stall forces full:** at level 2, unplug the tach (yellow) wire. Within 2 s *Fan stalled* appears and the fan goes to full. Plug it back: the alarm clears and the fan returns to level 2.
13. **Battery calibration:** with the battery connected, *Settings → Battery*: type the meter's reading, *Calibrate*. The app's battery V matches within a second and after a power cycle. If the note says the trim is far from 1, check the 22k divider resistor.
14. **Runtime:** with the fan running a few minutes, the screen's top right and the app show a runtime. Write down the starting runtime and time a real run to see how close it is.
15. **Bag calibration** (any plain bag that holds 30–200 L; a 13 gal / 50 L kitchen bag is plenty): follow *Settings → Flow calibration*. The fan must keep running until you've held the ring button. Each run should stop by itself within a second or two of the bag going taut. *Save and finish*. The flow then shows without "est", and the fan starts again.
16. **Update over Bluetooth:** flash this firmware once over USB. Then *Settings → Firmware*: the unit's version shows. The buttons stay grey until you unlock it (hold the ring button at power-on). Tap *Quit* under *Flow calibration*, then *Reinstall* (twice) with the fan at level 3: the bar runs for 1–2 minutes and the fan stays at level 3 throughout, then the unit restarts (full for 2 s, back to level 3) and the app reconnects showing the same version. Turn Bluetooth off halfway through one: the unit keeps running the old firmware and the card says the link dropped.
17. **Sensor missing at power-on:** with the sensor working once, switch off, unplug it, switch on: *Sensor fault* and full fan, and it stays there. Plug it back: about 5 s later the fan returns to its level (on the real firmware only once it's bag-calibrated).
18. **Sensor check** (after test 15, blower on the bench, mask or a partly covered hose fitted): at level 1, pull the throat (−) tube off. Within about 20 s: *Sensor fault* and full fan, until power-off. If it isn't caught, send the serial log. Then refit the tube, power-cycle and breathe through it for 10 minutes at each level: no false *Sensor fault*. Also leave it running 10 minutes untouched on the bench at levels 1 and 5: a false "reading stuck" in the log means the real sensor is steadier than assumed, so send the log.
   **Blocked tube:** at level 3, pinch both tubes shut for 40 s: *Sensor fault* or *Low flow*. If neither, send the log.
19. **Low flow at Max** (sound adapter, bag-calibrated): at Max, cover most of the filter inlets. *Low flow* within about 10 s. Uncover: it clears.
20. **Lock:** power-cycle without the button. Manual duty, the sweep and the update buttons are grey; levels still work.
21. **Test and real:** the serial log's first lines name the build. Test: cause an alarm (unplug the tach wire) and check there's no sound. Real, with a buzzer: the same alarm beeps fast within about 2 s, a press mutes it for 30 s, and pulling the sensor plug while muted starts it again.
