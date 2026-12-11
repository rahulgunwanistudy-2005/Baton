#!/bin/sh
# Build a bootable QNX 8.0 image for QEMU with Baton in /system/baton.
# Usage: scripts/qnx-image.sh [x86_64|aarch64le]. Run scripts/qnx-build.sh with the same
# architecture first. On a Mac, run both through scripts/qnx-docker.sh.
set -eu
arch=${1:-x86_64}
root=$(cd "$(dirname "$0")/.." && pwd)
build=$root/build-qnx-$arch
image=$root/build-qnx-image-$arch
ui=$root/ui/dist/index.html
[ -x "$build/baton-front" ] || { echo "run scripts/qnx-build.sh $arch first" >&2; exit 1; }

mkdir -p "$image/vm"
# root logs in over ssh with this key; scripts/qnx-qemu.sh forwards port 2222.
[ -f "$image/id_ed25519" ] || ssh-keygen -q -t ed25519 -N '' -C baton-qemu -f "$image/id_ed25519"
cd "$image/vm"
[ -d local ] || mkqnximage --type=qemu --arch="$arch" --ssh-ident="$image/id_ed25519.pub" --noprompt
{
    for file in "$build"/baton "$build"/baton-* "$build"/backends/*; do
        echo "[perms=0755] baton/${file#"$build"/}=$file"
    done
    echo "[perms=0755] baton/demo.sh=$root/scripts/demo.sh"
    echo "[perms=0755] baton/target-checks.sh=$root/scripts/target-checks.sh"
    if [ -f "$ui" ]; then
        echo "baton/index.html=$ui"
    fi
} > local/snippets/system_files.baton
mkqnximage --build
