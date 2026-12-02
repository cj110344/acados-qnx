#!/bin/bash
# Boot the mkqnximage QNX 8.0 aarch64le image with Homebrew QEMU on macOS.
#   run-qemu.sh        foreground, serial console on stdio (Ctrl-A X quits)
#   run-qemu.sh -d     background; console log in $QNX_VM_DIR/output/qemu.out
#   run-qemu.sh -k     stop the background VM
# Log in: ssh -F host/macos/ssh/config qnxvm-root   (or qnxvm for qnxuser)
#
# Why TCG (software emulation) and not HVF: with HVF, QEMU can only offer a
# GICv3 interrupt controller ("HVF does not support GICv2 emulation"), and on
# GICv3 the QNX 8.0 startup-qemu-virt stops at
#   gic_v3.c: ASSERT((use_memory_mapped_callouts == 0) ||
#                    (gicc_paddr_base != (~(paddr_t)0))) failed!
# (it selects memory-mapped GIC CPU interface callouts but the virt GICv3 has
# no GICC region). The mkqnximage defaults -- virt machine, GICv2, Cortex-A57 --
# boot fine under TCG. Timings measured in this VM are therefore emulated and
# only meaningful relative to each other.
set -euo pipefail
. "$(dirname "$0")/env.sh"
cd "$QNX_VM_DIR"
. output/options   # OPT_CPU, OPT_RAM, OPT_MACADDR written by mkqnximage

if [ "${1:-}" = "-k" ]; then
    [ -f output/qemu.pid ] && kill "$(cat output/qemu.pid)" && rm -f output/qemu.pid
    exit 0
fi

ARGS=(
    -machine virt,gic-version=2 -cpu cortex-a57 -accel tcg,thread=multi
    -smp "$OPT_CPU" -m "$OPT_RAM"
    -drive file=output/disk-qemu.vmdk,if=none,id=drv0 -device virtio-blk-device,drive=drv0
    # user-mode networking; guest sshd reachable at localhost:$QNX_VM_SSH_PORT
    -netdev "user,id=net0,hostfwd=tcp:127.0.0.1:${QNX_VM_SSH_PORT}-:22"
    -device virtio-net-device,netdev=net0,mac="$OPT_MACADDR"
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-device,rng=rng0
    -kernel output/ifs.bin
    -pidfile output/qemu.pid -display none
)

if [ "${1:-}" = "-d" ]; then
    rm -f output/qemu.out
    qemu-system-aarch64 "${ARGS[@]}" -serial file:output/qemu.out -monitor none -daemonize
    for _ in $(seq 1 90); do
        grep -q 'Startup complete' output/qemu.out 2>/dev/null && break
        sleep 2
    done
    tail -1 output/qemu.out
    echo "VM running (pid $(cat output/qemu.pid)); ssh -F $SSH_CONFIG qnxvm-root"
else
    exec qemu-system-aarch64 "${ARGS[@]}" -serial mon:stdio
fi
