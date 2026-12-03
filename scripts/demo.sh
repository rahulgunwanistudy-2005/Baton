#!/bin/sh
# Run the whole system on a development host: plant, front and control loop.
# Usage: scripts/demo.sh [build directory]. Stop it with Ctrl-C.
set -eu
build=${1:-build}
trap 'kill 0' INT TERM EXIT

"$build/baton-plant" &
sleep 0.3
# A desktop scheduler is not real-time, so allow backends longer than on QNX.
"$build/baton-front" -d "$build/backends" -t "${BATON_TIMEOUT_US:-20000}" &
sleep 0.5
"$build/baton-loop" -r "${BATON_RATE:-500}" &
if [ -x "$build/baton-telemetry" ]; then
    "$build/baton-telemetry" &
fi
wait
