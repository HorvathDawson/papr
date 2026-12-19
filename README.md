# PAPR

A DIY powered air-purifying respirator: 3D-printed parts as Onshape FeatureScripts, ESP32-S3 firmware and a Web Bluetooth phone app. Live at **https://dawsonhorvath.com/papr/**.

> **A personal build, not certified respiratory protection.** The firmware is built in stages; stages 1–4 are bench-only and must not be relied on while worn.

```
firmware/papr_fw/papr_fw.ino   ESP32-S3 firmware (opens in Arduino IDE as is)
platformio.ini                 firmware build settings, versions pinned
site/index.html                project page        -> dawsonhorvath.com/papr/
site/app/index.html            phone app           -> dawsonhorvath.com/papr/app/
site/flash/                    USB flasher         -> dawsonhorvath.com/papr/flash/
cad/featurescripts/            Onshape FeatureScripts for the printed parts
hardware/                      pinout, wiring, parts
worker/, wrangler.jsonc        Cloudflare Worker that serves the site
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

- **Normal updates:** open https://dawsonhorvath.com/papr/flash/ in Chrome or Edge on a computer, plug the DevKit's **UART** port in, and press *Connect and flash*. Tick *Erase device* the first time only. The image there is always the one built from `main`.
  On Linux your user must be in `dialout` (`sudo usermod -aG dialout $USER`, then log in again).
- **While writing code:** `pio run -t upload` from this repo.
- **Keeping versions:** push a tag (`git tag v0.1.0 && git push --tags`). The workflow attaches `papr-fw-v0.1.0.bin` to a GitHub Release, for rollback with esptool or `pio`.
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
pio run                      # build
pio run -t upload            # flash over USB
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
| cal `…0005` | read, notify, 15 B | Stage 5 |
| info `…0006` | read, 4 B | u8 protocol (1) · u8 hardware bits (b0 button, b1 OLED, b2 buzzer, b3 SDP810) · u8 stage · u8 bench |

Alarm bits: b0 low flow, b1 fan maxed, b2 filters soon, b3 batt low, b4 batt critical, b5 sensor fault, b6 muted, b7 fan stalled.
Modes: 0 running, 1 CAL ready, 2 CAL filling, 3 CAL run done, 4 bench.
Ops: 1 start bag run (1/3/5, CAL only) · 2 filters replaced · 3 save K · 4 discard runs · 5 set level 1–6 · 6 manual duty 0–100 (bench only) · 7 leave manual · 8 battery trim (arg = measured V×10 − 100).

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
- Alarms while the loop runs: **low flow** (b0) under 170 L/min for 5 s; **fan maxed** (b1) at 100 % and still 10 L/min short of the level for 5 s.
- `settings` grew to 26 B: bytes 16–25 = u16 flow for levels 1–5, L/min (170–400, each higher than the last, else the write keeps the old flows). 12- and 16-byte writes still work and leave the flows alone.
- `live` grew to 18 B: bytes 0–1 now carry the estimated flow ×10 while the sensor answers (0xFFFF otherwise), and bytes 16–17 = the flow being held ×10, 0xFFFF when the fan is on a duty preset, Max, manual or full. A reader of the first 16 bytes is unaffected.
- The app shows "holding ≈200 L/min" and the level flows on the buttons, and the *Levels* card lets you change them. The serial log adds a `target_lpm` column (and `est_lpm` is now the smoothed value the loop uses).

**Alarms switch and settings kept in flash (added Dec 18, backward compatible):**
- `settings` grew to 28 B: bytes 26–27 = u16 flags, b0 = alarms on. **Alarms are off by default.** Off, the unit still detects them and sends the bits in `live`, but the ring and screen don't show them and the button only changes level. A sensor fault still runs the fan at full either way. Turn them on from the app's *Battery and alarms* card.
- Everything in `settings` (bag, duty presets, flows, battery thresholds, alarms on/off) and the last level picked are saved in flash (NVS, key `cfg` + `cfgv` version, `lvl`) and come back after a power-off. Boot is still full speed for 2 s, then the saved level. Manual duty is never restored.
- A 12/16/26-byte write still works and leaves the later fields as they are.

If the SDP810 was found and then gives no good reading for 1 s, that's a sensor fault: alarm b5 and the fan goes to full (manual bench duty still works). Stage 1 ignores ops 1–4. An invalid settings write is not applied, and the app reads the values back to show what the unit kept.

## Bench tests, Stage 1

Run with the battery connected, filters fitted, the blower on the bench. Keep a meter on the battery.

1. **Boot to full:** switch on. The fan starts at full and drops to level 3 about 2 s later. Serial shows `# PAPR Stage 1 …` then 1 line/s.
2. **Connect:** app → *Connect* → *PAPR*. Within 1 s RPM, duty and battery appear and update 5 times a second (watch the chart scroll). The orange bench banner shows.
3. **Levels:** tap 1, 2, 3, 4, 5, Max. Each one is audible, and RPM settles within 3 s.
4. **Manual 0 %:** drag the slider to 0 and let go. **Write down whether the blower stops or idles, and the RPM.** Then 100 %: RPM should match Max. *Back to levels* returns to the level.
5. **Stall:** at level 3, unplug the tach (yellow) wire. *Fan stalled – no tach signal* appears within 2 s. Plug it back in and the alarm clears.
6. **App closed:** set level 4, close Chrome (or turn Bluetooth off). The fan stays at level 4. Repeat from manual 30 %: the fan goes back to its level, not 30 %.
7. **Reset = full:** press the DevKit's RST button. The fan is at full until the firmware has started, then level 3.
8. **Battery trim:** enter your meter's reading, *Send*. The app's battery figure moves to match within ~1 s and still matches after a power cycle.
9. **Sweep:** *Start sweep* (about 70 s), then *Copy CSV*, and paste the CSV back for the Stage 5 fan table, along with your result from test 4. With the pressure sensor fitted, the CSV has a Δp column too.
10. **Pressure sensor** (if plugged in): the app shows Δp, a rough flow and the air temperature. Δp goes up with fan speed. Negative means the two tubes are swapped. Unplug the sensor cable: *Sensor fault* appears within about a second and the fan goes to full; plug it back in and it clears.
11. **Flow levels** (with the sensor): at level 3 the app shows *holding ≈200 L/min* and the flow settles near 200 within a few seconds while the duty moves on its own. Step 1 → 5 and back: each settles without swinging far past. Partly cover the filter inlets: duty rises to keep the flow. Cover them fully: *Fan maxed* within about 5 s. If the flow hunts up and down, send the serial log.
