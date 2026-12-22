# Prompt for the next PAPR chat

Copy everything below the line into a new chat.

---

I'm building a DIY PAPR (powered air-purifying respirator). Everything lives in my public repo **HorvathDawson/papr** (branch `main`). Attach and clone it first, and read `README.md`, `hardware/README.md` and `firmware/papr_fw/papr_fw.ino` before changing anything. Don't redo work that's already there.

## What's in the repo

- `firmware/papr_fw/papr_fw.ino`: Stage 1 firmware. It builds cleanly with PlatformIO (`platformio.ini`: pioarduino 55.03.39 / Arduino-ESP32 3.3.9, NimBLE-Arduino 2.6.0, board esp32-s3-devkitc-1).
- `site/`: the web pages, served at dawsonhorvath.com/papr/.
  - `index.html`: the landing page, with links to Build, App and Flasher.
  - `build/`: the guide, one page per step: `parts`, `board`, `wiring`, `power-on`, `case`, `test`, plus `swaps` (which parts can be replaced, linked from `parts`). `case` is the place for the new design (look for the NEW DESIGN comment); `power-on` and `test` link to the flasher and the app. `assets/guide.js` keeps the buzzer choice and the ticks.
  - `app/`: the Web Bluetooth phone app. It's a single self-contained file and has a demo mode that speaks the same bytes as the firmware.
  - `flash/`: the ESP Web Tools flasher.
  - `assets/papr.css`: the shared styles.
- `scripts/build-site.sh` copies `site/` to `dist/papr/` and adds the firmware image. `scripts/board.py` draws `site/build/board/*.svg`, one picture per soldering step.
- `worker/`, `wrangler.jsonc`: Cloudflare Worker `papr`. My portfolio Worker forwards `/papr/*` to it through a service binding.
- `.github/workflows/build.yml`: builds the firmware and site, deploys to Cloudflare if the secrets exist, and makes a release on `v*` tags.
- `cad/render/`: CadQuery scripts that drew the portfolio card art (exploded view → assembled, with airflow arrows). The STEP inputs aren't committed.
- `cad/featurescripts/`: meant to hold my Onshape FeatureScripts for version control. **They aren't in there yet.** I'll upload them: adapter + plenum, bayonet socket, insert joint + PWM mount, M12 receptacle and filter boss. Add each one with a version table in that folder's README.

## Hardware and safety rules (these don't change)

- The board is an ESP32-S3-DevKitC-1 clone. Never use GPIO35–37. Pin map: `hardware/README.md`.
- The blower is a San Ace 9BMB12P2K01. GPIO12 drives an inverting 2N2925 (25 kHz, 10-bit). With the control wire open, the blower runs full speed, and that's the fail-safe.
- Boot at full fan. Nothing over Bluetooth may stop or slow the blower below safe flow while it's worn. Manual duty is allowed in bench mode only.
- Minimum 170 L/min and minimum 25 % duty in normal mode.
- A Bluetooth disconnect never stops the fan. A sensor fault means full fan plus an alarm bit.
- Protocol: `README.md` → "Bluetooth protocol (version 1)". **Ask me before changing it in a way that breaks earlier stages.**

## Stages

1. Fan + Bluetooth: **done** (firmware, app, build guide, flasher).
2. Ring button on GPIO2 + RGB ring light on GPIO39–42. **Next.**
3. OLED (I²C 47/48).
4. Buzzer (GPIO21, optional: the build guide offers a no-buzzer board, so alarms must still work on the ring light and app without one) and alarms.
5. SDP810 flow sensor across the venturi, closed-loop flow, bag calibration.
6. Wearable: settings kept in flash, normal mode.

Do one stage at a time: complete and testable, then stop. For each stage, update the firmware, the app (show the new panels when the info hardware bits say so) and add that stage's section to the build guide.

## How I want the pages

Keep them simple. Use my website's colours and fonts (navy `#0e1430`, gold `#f3de40`, Playfair Display / Lora / Space Mono), but no extra graphics or decoration. Text should be short and sound like a person wrote it. Keep things easy to use: the landing page points straight to the build guide, the app and the flasher.

## Things still open on my side

- Add `CLOUDFLARE_API_TOKEN` and `CLOUDFLARE_ACCOUNT_ID` secrets to the papr repo so it deploys.
- Then merge portfolio PR branch `papr-project` (HorvathDawson/portfolio-website). It adds the card and the `/papr/*` route. The card has `draft: true` until I want it public.
- Check the licence on the 3M mask model used in the card art. The STL files for printing aren't in the repo yet.

Start by confirming you've read the repo, then ask what I want to do first (Stage 2, or adding the FeatureScripts).
