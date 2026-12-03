#!/bin/sh
# Build a bootable QNX 8.0 image for QEMU with Baton in /system/baton.
# Usage: scripts/qnx-image.sh. Run scripts/qnx-build.sh x86_64 first.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build=$root/build-qnx-x86_64
image=$root/build-qnx-image
ui=$root/ui/dist/index.html
[ -x "$build/baton-front" ] || { echo "run scripts/qnx-build.sh x86_64 first" >&2; exit 1; }

mkdir -p "$image"
cd "$image"
[ -d local ] || mkqnximage --type=qemu --arch=x86_64 --build
{
    for file in "$build"/baton "$build"/baton-* "$build"/backends/*; do
        echo "[perms=0755] baton/${file#"$build"/}=$file"
    done
    echo "[perms=0755] baton/demo.sh=$root/scripts/demo.sh"
    if [ -f "$ui" ]; then
        echo "baton/index.html=$ui"
    fi
} > local/snippets/system_files.baton
mkqnximage --build
