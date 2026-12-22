#!/bin/sh
# Assembles dist/papr/ from site/ plus the two firmware images (test and real),
# for the Worker. Build the firmware first (pio run) to include them; without
# them the flasher page says no firmware is present.
set -e
cd "$(dirname "$0")/.."
rm -rf dist
mkdir -p dist/papr
cp -R site/. dist/papr/
DIR=dist/papr/flash/firmware

# USB flasher manifest. It writes the parts at their own offsets and leaves the
# gaps alone, so NVS (0x9000-0xDFFF: settings, trim, K, last level) survives a
# flash unless "Erase device" is ticked. A single factory image at 0 would
# overwrite it with padding.
manifest() {   # kind, version
  cat <<JSON
{
  "name": "PAPR $1 firmware",
  "version": "$2",
  "new_install_prompt_erase": true,
  "builds": [
    {
      "chipFamily": "ESP32-S3",
      "parts": [
        { "path": "bootloader.bin", "offset": 0 },
        { "path": "partitions.bin", "offset": 32768 },
        { "path": "otadata.bin", "offset": 57344 },
        { "path": "papr-app-$1.bin", "offset": 65536 }
      ]
    }
  ]
}
JSON
}

ok=1
for k in test real; do
  for f in firmware.factory.bin firmware.bin bootloader.bin partitions.bin; do
    [ -f ".pio/build/$k/$f" ] || { ok=0; echo "missing: .pio/build/$k/$f"; }
  done
done

if [ $ok = 1 ]; then
  # Bootloader and partition table are the same for both builds.
  cp .pio/build/test/bootloader.bin .pio/build/test/partitions.bin "$DIR/"
  # otadata, erased (8 KB of 0xFF, like Arduino's boot_app0.bin): boot the app at 0x10000
  # next, even if the unit had moved to the other slot after a Bluetooth update.
  python3 -c "import sys; sys.stdout.buffer.write(b'\xff' * 8192)" > "$DIR/otadata.bin"
  for k in test real; do
    # factory = bootloader + partitions + app in one, for the release;
    # app = the app alone: USB flasher part, and updates over Bluetooth
    cp ".pio/build/$k/firmware.factory.bin" "$DIR/papr-fw-$k.bin"
    cp ".pio/build/$k/firmware.bin" "$DIR/papr-app-$k.bin"
    manifest $k "$(python3 scripts/fw_version.py $k)" > "$DIR/manifest-$k.json"
  done
  cp "$DIR/manifest-test.json" "$DIR/manifest.json"   # for build guide pages cached from before the guide linked to the flasher
  entry() { printf '"version": "%s", "path": "papr-app-%s.bin", "size": %s' "$(python3 scripts/fw_version.py "$1")" "$1" "$(wc -c < "$DIR/papr-app-$1.bin" | tr -d ' ')"; }
  # The top level repeats the test build for app pages cached from before there were two.
  printf '{ %s,\n  "test": { %s },\n  "real": { %s } }\n' "$(entry test)" "$(entry test)" "$(entry real)" > "$DIR/ota.json"
  cat "$DIR/ota.json"
else
  rm -f "$DIR/manifest.json"
  echo "no firmware builds found: flasher and app updates will have nothing to offer"
  # In CI the firmware was just built, so a missing part is a broken build.
  if [ -n "$CI" ]; then echo "::error title=Firmware parts missing::$(ls .pio/build/* 2>&1 | tr '\n' ' ')"; exit 1; fi
fi
