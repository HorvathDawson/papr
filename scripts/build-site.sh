#!/bin/sh
# Assembles dist/papr/ from site/ plus the firmware image, for the Worker.
# Build the firmware first (pio run) to include it; without it the flasher
# page says no firmware is present.
set -e
cd "$(dirname "$0")/.."
rm -rf dist
mkdir -p dist/papr
cp -R site/. dist/papr/

B=.pio/build/papr
BIN=$B/firmware.factory.bin   # bootloader + partitions + app in one, for the release
APP=$B/firmware.bin           # the app alone: USB flasher part, and updates over Bluetooth
DIR=dist/papr/flash/firmware
MAN=$DIR/manifest.json
if [ -f "$BIN" ] && [ -f "$APP" ] && [ -f "$B/bootloader.bin" ] && [ -f "$B/partitions.bin" ]; then
  cp "$BIN" "$DIR/papr-fw.bin"
  cp "$APP" "$DIR/papr-app.bin"
  cp "$B/bootloader.bin" "$DIR/bootloader.bin"
  cp "$B/partitions.bin" "$DIR/partitions.bin"
  # otadata, erased (8 KB of 0xFF, like Arduino's boot_app0.bin): boot the app at 0x10000
  # next, even if the unit had moved to the other slot after a Bluetooth update.
  python3 -c "import sys; sys.stdout.buffer.write(b'\xff' * 8192)" > "$DIR/otadata.bin"
  VER=$(python3 scripts/fw_version.py --plain)
  # The USB flasher writes the parts at their own offsets and leaves the gaps
  # alone, so NVS (0x9000-0xDFFF: settings, trim, K, last level) survives a
  # flash unless "Erase device" is ticked. A single factory image at 0 would
  # overwrite it with padding.
  cat > "$MAN" <<JSON
{
  "name": "PAPR firmware",
  "version": "${VER}",
  "new_install_prompt_erase": true,
  "builds": [
    {
      "chipFamily": "ESP32-S3",
      "parts": [
        { "path": "bootloader.bin", "offset": 0 },
        { "path": "partitions.bin", "offset": 32768 },
        { "path": "otadata.bin", "offset": 57344 },
        { "path": "papr-app.bin", "offset": 65536 }
      ]
    }
  ]
}
JSON
  SIZE=$(wc -c < "$APP" | tr -d ' ')
  printf '{\n  "version": "%s",\n  "path": "papr-app.bin",\n  "size": %s\n}\n' "$VER" "$SIZE" > "$DIR/ota.json"
  echo "firmware $VER ($SIZE bytes)"
else
  rm -f "$MAN"
  echo "no firmware build found in $B: flasher and app updates will have nothing to offer"
  # In CI the firmware was just built, so a missing part is a broken build.
  if [ -n "$CI" ]; then echo "::error title=Firmware parts missing::$(ls $B 2>&1 | tr '\n' ' ')"; exit 1; fi
fi
