#!/bin/sh
# Cross-compile Baton for QNX 8.0.
# Usage: scripts/qnx-build.sh [x86_64|aarch64le]. Source qnxsdp-env.sh first.
set -eu
arch=${1:-x86_64}
root=$(cd "$(dirname "$0")/.." && pwd)
build=$root/build-qnx-$arch

cmake -S "$root" -B "$build" -DQNX_ARCH="$arch" -DBUILD_TESTING=OFF \
    -DCMAKE_TOOLCHAIN_FILE="$root/cmake/qnx.toolchain.cmake"
cmake --build "$build" -j4
