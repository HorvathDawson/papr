#!/bin/sh
# Builds papr_fw.ino for this computer and runs every scenario in main.cpp.
cd "$(dirname "$0")" || exit 1
EXE=$(mktemp) && trap 'rm -f "$EXE"' EXIT
g++ -std=gnu++17 -O1 -Istubs -DFW_BENCH_ONLY=0 -o "$EXE" main.cpp || exit 1
bad=0
# The same safety cases on the real build, then everything on the test build.
for args in real cal-alone cal-app healthy "leak 200 176 1" missing-after leak-uncalibrated stuck-reading low-flow low-flow-breathing low-flow-sudden stuck-button sensor-lost; do
  # shellcheck disable=SC2086
  "$EXE" $args || bad=1
done
echo "---- test build ----"
g++ -std=gnu++17 -O1 -Istubs -DFW_BENCH_ONLY=1 -o "$EXE" main.cpp || exit 1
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
stuck-reading
cal-alone
cal-app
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
test-silent
LIST
[ $bad = 0 ] && echo "all scenarios passed" || echo "SOME SCENARIOS FAILED"
exit $bad
