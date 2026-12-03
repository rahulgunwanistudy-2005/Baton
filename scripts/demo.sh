#!/bin/sh
# Run the whole system: plant, front, control loop and telemetry. Stop it with Ctrl-C.
# Usage: scripts/demo.sh [directory holding the programs]
set -eu
bin=${1:-build}
if [ "$(uname -s)" = QNX ]; then
    timeout_us=800
    telemetry="-b 0.0.0.0 -u $bin/index.html"
else
    # A desktop scheduler is not real-time, so allow backends longer than on QNX.
    timeout_us=20000
    telemetry=
fi
pids=
trap 'kill $pids 2>/dev/null || true' EXIT
trap 'exit 130' INT TERM

"$bin/baton-plant" &
pids="$pids $!"
"$bin/baton-front" -d "$bin/backends" -t "${BATON_TIMEOUT_US:-$timeout_us}" &
pids="$pids $!"
"$bin/baton-loop" -r "${BATON_RATE:-500}" &
pids="$pids $!"
# $telemetry is split into words on purpose.
"$bin/baton-telemetry" $telemetry &
pids="$pids $!"
wait
