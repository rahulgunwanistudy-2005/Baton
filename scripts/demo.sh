#!/bin/sh
# Run the whole system on a development host: plant, front and control loop.
# Usage: scripts/demo.sh [build directory]. Stop it with Ctrl-C.
set -eu
build=${1:-build}
pids=
trap 'kill $pids 2>/dev/null || true' EXIT
trap 'exit 130' INT TERM

"$build/baton-plant" &
pids="$pids $!"
# A desktop scheduler is not real-time, so allow backends longer than on QNX.
"$build/baton-front" -d "$build/backends" -t "${BATON_TIMEOUT_US:-20000}" &
pids="$pids $!"
"$build/baton-loop" -r "${BATON_RATE:-500}" &
pids="$pids $!"
if [ -x "$build/baton-telemetry" ]; then
    "$build/baton-telemetry" &
    pids="$pids $!"
fi
wait
