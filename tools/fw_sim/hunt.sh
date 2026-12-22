#!/bin/sh
# Fault hunt on the real build. Fails on a crash, or on a missed or false alarm on a healthy unit.
# Missed alarms with a fault present are listed, not failed: some can't be caught with this sensor.
# Usage: hunt.sh [cases per fault] [first seed]; V=1 lists every flagged case.
cd "$(dirname "$0")" || exit 1
N=${1:-200}; SEED=${2:-1}; J=$(nproc)
DIR=$(mktemp -d) && trap 'rm -rf "$DIR"' EXIT
g++ -std=gnu++17 -O2 -Istubs -DFW_BENCH_ONLY=0 -o "$DIR/hunt" hunt.cpp || exit 1
cd "$DIR" || exit 1
all() {   # cases, faults at once, calibrated
  p=0; while [ $p -lt "$J" ]; do { ./hunt "$1" "$SEED" "$2" "$3" $p "$J" "${V:-0}" || touch bad; } & p=$((p + 1)); done; wait
}
echo "== no fault: false alarms";                                 all $((N * 10)) 0 1
echo "== no fault: restarts, stray phone writes, button presses"; CHAOS=1; export CHAOS; all $((N * 5)) 0 1; unset CHAOS
echo "== one fault, bag-calibrated";                              all "$N" 1 1
echo "== one fault, never calibrated";                            all "$N" 1 0
echo "== three faults at once";                                   all "$N" 3 1
[ ! -e bad ] || { echo "HUNT FAILED"; exit 1; }
