#!/bin/sh
# frames/*.pkl -> outline-exploded.webp, colored-sprite.webp, airflow.svg in out/
set -e
cd "$(dirname "$0")"
python3 draw.py sheet
mkdir -p frames 2>/dev/null; python3 airflow.py
mkdir -p out
python3 - <<'PY'
from PIL import Image
FW, FH, COLS = 900, 630, 6
o = Image.open("outline-sheet.png")
k = 23
o.crop(((k % COLS) * FW, (k // COLS) * FH, (k % COLS + 1) * FW, (k // COLS + 1) * FH)).save("out/outline-exploded.webp", quality=92, method=6)
Image.open("colored-sheet.png").save("out/colored-sprite.webp", quality=88, method=6)
PY
cp airflow.svg out/airflow.svg
ls -la out
