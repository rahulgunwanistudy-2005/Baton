#!/bin/sh
# Boot the image from scripts/qnx-image.sh. The terminal becomes the QNX console.
# Usage: scripts/qnx-qemu.sh [x86_64|aarch64le]
# On the console:  /system/baton/demo.sh /system/baton &
# The UI is then at http://localhost:8080. For ssh as root:
#   ssh -p 2222 -i build-qnx-image-<arch>/id_ed25519 root@localhost
# Leave with Ctrl-A, then X.
set -eu
arch=${1:-x86_64}
cd "$(dirname "$0")/../build-qnx-image-$arch/vm"
net=user,id=net0,hostfwd=tcp:127.0.0.1:8080-:8080,hostfwd=tcp:127.0.0.1:2222-:22
common="-m 1G -smp 2 -nographic -serial mon:stdio -kernel output/ifs.bin
    -object rng-random,filename=/dev/urandom,id=rng0 -netdev $net"

case $arch in
x86_64)
    if [ -w /dev/kvm ]; then
        accel="-enable-kvm -cpu host"
    else
        echo "No KVM: the CPU is emulated, so deadline counts mean nothing." >&2
        accel="-cpu max"
    fi
    # $accel and $common are split into words on purpose.
    exec qemu-system-x86_64 $accel $common \
        -drive file=output/disk-qemu.vmdk,if=ide \
        -device virtio-net-pci,netdev=net0 -device virtio-rng-pci,rng=rng0
    ;;
aarch64le)
    # Emulated, even on Apple silicon: Apple's hypervisor offers only a GICv3 without
    # the system-register interface that QNX's startup-qemu-virt expects.
    echo "The CPU is emulated, so deadline counts are not real-time results." >&2
    exec qemu-system-aarch64 -machine virt-8.2 -cpu cortex-a57 $common \
        -drive file=output/disk-qemu.vmdk,if=none,id=drv0 -device virtio-blk-device,drive=drv0 \
        -device virtio-net-device,netdev=net0 -device virtio-rng-device,rng=rng0
    ;;
*)
    echo "unknown architecture: $arch" >&2
    exit 1
    ;;
esac
