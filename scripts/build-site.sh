#!/bin/sh
# Assembles dist/papr/ from site/ plus the firmware image, for the Worker.
# Build the firmware first (pio run) to include it; without it the flasher
# page says no firmware is present.
set -e
cd "$(dirname "$0")/.."
rm -rf dist
mkdir -p dist/papr
cp -R site/. dist/papr/

BIN=.pio/build/papr/firmware.factory.bin   # bootloader + partitions + app, for USB (offset 0)
APP=.pio/build/papr/firmware.bin           # the app alone, for updates over Bluetooth
DIR=dist/papr/flash/firmware
MAN=$DIR/manifest.json
if [ -f "$BIN" ] && [ -f "$APP" ]; then
  cp "$BIN" "$DIR/papr-fw.bin"
  cp "$APP" "$DIR/papr-app.bin"
  VER=$(python3 scripts/fw_version.py --plain)
  sed -i.bak "s/\"version\": *\"[^\"]*\"/\"version\": \"${VER}\"/" "$MAN" && rm -f "$MAN.bak"
  SIZE=$(wc -c < "$APP" | tr -d ' ')
  printf '{\n  "version": "%s",\n  "path": "papr-app.bin",\n  "size": %s\n}\n' "$VER" "$SIZE" > "$DIR/ota.json"
  echo "firmware $VER ($SIZE bytes for Bluetooth updates)"
else
  rm -f "$MAN"
  echo "no firmware build found ($BIN): flasher and app updates will have nothing to offer"
fi
