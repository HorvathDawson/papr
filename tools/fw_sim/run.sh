#!/bin/sh
# Builds papr_fw.ino for this computer and runs every scenario in main.cpp.
cd "$(dirname "$0")" || exit 1
EXE=$(mktemp) && trap 'rm -f "$EXE"' EXIT
g++ -std=gnu++17 -O1 -Istubs -o "$EXE" main.cpp || exit 1
bad=0
while read -r args; do
  # shellcheck disable=SC2086
  "$EXE" $args || bad=1
done <<LIST
healthy
leak 100 176 1
leak 200 176 1
leak 300 176 1
leak 400 176 1
leak 100 260 1
leak 200 260 1
leak 300 260 1
leak 400 260 1
leak-uncalibrated
missing
missing-after
missing-forget
low-flow
low-flow-breathing
low-flow-sudden
locked
unlocked
stuck-button
sensor-lost
LIST
[ $bad = 0 ] && echo "all scenarios passed" || echo "SOME SCENARIOS FAILED"
exit $bad
