#!/bin/bash
# Boot the mkqnximage QNX 8.0 x86_64 image with QEMU + KVM on a Linux host
# (Ubuntu 24.04, also inside WSL2 when /dev/kvm is available).
#   run-qemu-kvm.sh        foreground, serial console on stdio (Ctrl-A X quits)
#   run-qemu-kvm.sh -d     background; console log in <vm>/output/qemu.out
#   run-qemu-kvm.sh -k     stop the background VM
# Environment: QEMU_SMP (default 8), QEMU_RAM (default from the image, 2G),
#   QNX_VM_SSH_PORT (default 2223), QEMU_ACCEL=tcg to run without KVM
#   (e.g. a smoke test on macOS: functional only, timings meaningless).
# Log in: ssh -p 2223 -i ssh/qnxvm_ed25519 root@127.0.0.1
#
# The QEMU arguments follow mkqnximage's own qemu/runimage for x86_64
# (IDE disk, virtio-net-pci, virtio-rng-pci, -kernel ifs.bin), with
# user-mode networking instead of a host bridge so no root setup is needed.
set -euo pipefail
. "$(dirname "$0")/common.sh"
cd "$QNX_VM_DIR"
. output/options   # OPT_RAM, OPT_MACADDR written by mkqnximage

if [ "${1:-}" = "-k" ]; then
    [ -f output/qemu.pid ] && kill "$(cat output/qemu.pid)" && rm -f output/qemu.pid
    exit 0
fi

if [ "${QEMU_ACCEL:-kvm}" = kvm ]; then
    if [ ! -w /dev/kvm ]; then
        echo "/dev/kvm is missing or not writable (sudo usermod -aG kvm \$USER, then log in again)" >&2
        exit 1
    fi
    ACCEL=(-accel kvm -cpu host)
else
    ACCEL=(-accel "$QEMU_ACCEL" -cpu max)
fi

ARGS=(
    -machine pc "${ACCEL[@]}" -smp "${QEMU_SMP:-8}" -m "${QEMU_RAM:-$OPT_RAM}"
    -drive file=output/disk-qemu.vmdk,if=ide,id=drv0
    -netdev "user,id=net0,hostfwd=tcp:127.0.0.1:${QNX_VM_SSH_PORT}-:22"
    -device virtio-net-pci,netdev=net0,mac="$OPT_MACADDR"
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0
    -kernel output/ifs.bin
    -pidfile output/qemu.pid -display none
)

if [ "${1:-}" = "-d" ]; then
    rm -f output/qemu.out
    qemu-system-x86_64 "${ARGS[@]}" -serial file:output/qemu.out -monitor none -daemonize
    for _ in $(seq 1 120); do
        grep -q 'Startup complete' output/qemu.out 2>/dev/null && break
        sleep 1
    done
    tail -1 output/qemu.out
    echo "VM running (pid $(cat output/qemu.pid)); ssh -p $QNX_VM_SSH_PORT root@127.0.0.1 $(ssh_opts)"
else
    exec qemu-system-x86_64 "${ARGS[@]}" -serial mon:stdio
fi
