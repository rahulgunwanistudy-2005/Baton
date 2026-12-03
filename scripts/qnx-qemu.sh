#!/bin/sh
# Boot the image from scripts/qnx-image.sh. The terminal becomes the QNX console.
# On the console:  /system/baton/demo.sh /system/baton &
# The UI is then at http://localhost:8080. Leave with Ctrl-A, then X.
set -eu
cd "$(dirname "$0")/../build-qnx-image"
if [ -w /dev/kvm ]; then
    cpu="-enable-kvm -cpu host"
else
    echo "No KVM: the CPU is emulated, so deadline counts mean nothing." >&2
    cpu="-cpu max"
fi
# $cpu is split into words on purpose.
exec qemu-system-x86_64 $cpu -smp 2 -m 1G -nographic -serial mon:stdio \
    -kernel output/ifs.bin -drive file=output/disk-qemu.vmdk,if=ide \
    -netdev user,id=net0,hostfwd=tcp:127.0.0.1:8080-:8080 -device virtio-net-pci,netdev=net0 \
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0
