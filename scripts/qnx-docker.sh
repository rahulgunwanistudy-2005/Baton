#!/bin/sh
# Run a command with the QNX 8.0 tools in a Linux container. For Macs.
# Usage: scripts/qnx-docker.sh <command...>, e.g. scripts/qnx-docker.sh scripts/qnx-build.sh aarch64le
# Needs Docker and the SDP in ~/qnx800 (override with QNX_SDP). The home folder is
# mounted at the same path, so paths and file owners match on both sides.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
sdp=${QNX_SDP:-$HOME/qnx800}
image=baton-qnx-build
[ -f "$sdp/qnxsdp-env.sh" ] || { echo "no QNX SDP at $sdp" >&2; exit 1; }
if ! docker image inspect "$image" >/dev/null 2>&1; then
    docker build --platform linux/amd64 --build-arg UID="$(id -u)" --build-arg GID="$(id -g)" \
        -t "$image" "$root/docker"
fi
tty=
[ -t 0 ] && tty=-t
# $tty is split into words on purpose.
exec docker run --rm -i $tty --platform linux/amd64 --user "$(id -u):$(id -g)" \
    -e HOME="$HOME" -v "$HOME:$HOME" -w "$root" "$image" \
    bash -c 'source "$0/qnxsdp-env.sh" >/dev/null && exec "$@"' "$sdp" "$@"
