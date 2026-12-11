#!/bin/sh
# On a running system, try each kind of swap, soak one lane, and print the report.
# Usage: scripts/target-checks.sh [directory holding the programs] [number of soak swaps]
set -u
bin=${1:-build}
swaps=${2:-1000}
out=$(mktemp)

run() {
    echo "\$ baton $*"
    "$bin/baton" "$@" > "$out" 2>&1
    rc=$?
    # Drop the progress lines; keep the events.
    tr '\r\033' '\n\n' < "$out" | sed 's/^\[K//' | grep -v -e '^shadow: ' -e '^probation: ' -e '^$'
    echo "(exit $rc)"
    echo
}

run deploy controller controller-v2-lqr
run deploy controller controller-v3-unstable
run deploy controller controller-v4-crash --force
run deploy actuator actuator-v2 --allow-change 120
run soak controller controller-v1-pd "$swaps"
"$bin/baton" report
rm -f "$out"
