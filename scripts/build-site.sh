#!/bin/sh
# Assembles dist/papr/ from site/ plus the firmware image, for the Worker.
# Build the firmware first (pio run) to include it; without it the flasher
# page says no firmware is present.
set -e
cd "$(dirname "$0")/.."
rm -rf dist
mkdir -p dist/papr
cp -R site/. dist/papr/

BIN=.pio/build/papr/firmware.factory.bin
MAN=dist/papr/flash/firmware/manifest.json
if [ -f "$BIN" ]; then
  cp "$BIN" dist/papr/flash/firmware/papr-fw.bin
  STAGE=$(sed -n 's/^#define FW_STAGE[[:space:]]*\([0-9]*\).*/\1/p' firmware/papr_fw/papr_fw.ino | head -1)
  SHA=${GITHUB_SHA:-$(git rev-parse HEAD 2>/dev/null || echo local)}
  VER="stage${STAGE}-$(date -u +%Y%m%d)-$(echo "$SHA" | cut -c1-7)"
  sed -i.bak "s/\"version\": *\"[^\"]*\"/\"version\": \"${VER}\"/" "$MAN" && rm -f "$MAN.bak"
  echo "firmware $VER"
else
  rm -f "$MAN"
  echo "no firmware build found ($BIN): flasher will have nothing to flash"
fi
