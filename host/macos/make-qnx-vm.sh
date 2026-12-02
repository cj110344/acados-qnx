#!/bin/bash
# Build a QNX 8.0 QEMU image with mkqnximage (in the container).
#   make-qnx-vm.sh [--arch aarch64le|x86_64]     (default aarch64le)
#   aarch64le -> $QNX_VM_DIR (default out/qnx-vm), boot with run-qemu.sh (TCG)
#   x86_64    -> $QNX_VM_DIR_X86 (default out/qnx-vm-x86_64), boot on a Linux
#                KVM host with host/linux/run-qemu-kvm.sh
#   1. aarch64le: install the QEMU "virt" board support and virtio drivers
#   2. generate an ssh key pair (host/macos/ssh/, git-ignored) and build it into
#      the image so root can log in without a password
#   3. mkqnximage --type=qemu --arch=aarch64le ...
# Output: <vm dir>/output/{ifs.bin,disk-qemu.vmdk}.
set -euo pipefail
. "$(dirname "$0")/env.sh"

ARCH=aarch64le
case "${1:-}" in
--arch) ARCH=${2:?}; shift 2 ;;
--arch=*) ARCH=${1#--arch=}; shift ;;
esac
case "$ARCH" in
aarch64le) VM_DIR=$QNX_VM_DIR; VM_HOSTNAME=qnxmpc ;;
x86_64) VM_DIR=$QNX_VM_DIR_X86; VM_HOSTNAME=qnxmpc-x86 ;;
*) echo "usage: $0 [--arch aarch64le|x86_64]" >&2; exit 2 ;;
esac

# 1. packages. startup-qemu-virt comes from com.qnx.qnx800.target.qemuvirt;
# without it mkqnximage fails with "Host file 'startup-qemu-virt' not available".
PKGS=com.qnx.qnx800.target.qemuvirt
PKGS+=,com.qnx.qnx800.target.driver.virtio.startup
PKGS+=,com.qnx.qnx800.target.driver.virtio
PKGS+=,com.qnx.qnx800.target.driver.virtio.devb
PKGS+=,com.qnx.qnx800.target.net.devsvirtio
# (x86_64 boots with startup-x86 from the base SDP and needs no extra package.)
if [ "$ARCH" = aarch64le ] &&
    [ ! -e "$QNX_HOME_DIR/qnx800/target/qnx/aarch64le/boot/sys/startup-qemu-virt" ]; then
    qnx_docker -- "$C_HOME/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt" \
        "@$C_HOME/.qnx/myqnx.opts" -destination "$C_HOME/qnx800" -installPackage "$PKGS"
fi

# 2. ssh key and config
if [ ! -f "$SSH_KEY" ]; then
    ssh-keygen -q -t ed25519 -N '' -C qnx-vm -f "$SSH_KEY"
fi
sed -e "s|@SSH_KEY@|$SSH_KEY|" -e "s|@SSH_PORT@|$QNX_VM_SSH_PORT|" \
    "$HOST_DIR/ssh/config.template" > "$SSH_CONFIG"

# 3. image. mkqnximage accepts --cpu 1..4; it is only used for QEMU's -smp,
# so the run scripts may start more CPUs. --sshd-pregen bakes the sshd host
# keys into the image (needs ssh-keygen in the container).
mkdir -p "$VM_DIR"
vm=$(to_container_path "$VM_DIR")
pub=$(to_container_path "$SSH_KEY.pub")
qnx_docker -w "$vm" -- bash -c "source ~/qnx800/qnxsdp-env.sh >/dev/null && \
    mkqnximage --noprompt --type=qemu --arch=$ARCH --cpu=4 --ram=2G \
        --data-size=1024 --hostname=$VM_HOSTNAME --ssh-ident=$pub --sshd-pregen=yes --build"
ls -l "$VM_DIR/output/ifs.bin" "$VM_DIR/output/disk-qemu.vmdk"
if [ "$ARCH" = x86_64 ]; then
    echo "next: host/macos/make-x86-bundle.sh, then host/linux/run-qemu-kvm.sh on a KVM host"
else
    echo "next: host/macos/run-qemu.sh -d"
fi
