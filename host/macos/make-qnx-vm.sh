#!/bin/bash
# Build a QNX 8.0 aarch64le QEMU image with mkqnximage (in the container).
#   1. install the QEMU "virt" board support and virtio drivers with the QSC CLI
#   2. generate an ssh key pair (host/macos/ssh/, git-ignored) and build it into
#      the image so root can log in without a password
#   3. mkqnximage --type=qemu --arch=aarch64le ...
# Output: $QNX_VM_DIR/output/{ifs.bin,disk-qemu.vmdk}. Boot it with run-qemu.sh.
set -euo pipefail
. "$(dirname "$0")/env.sh"

# 1. packages. startup-qemu-virt comes from com.qnx.qnx800.target.qemuvirt;
# without it mkqnximage fails with "Host file 'startup-qemu-virt' not available".
PKGS=com.qnx.qnx800.target.qemuvirt
PKGS+=,com.qnx.qnx800.target.driver.virtio.startup
PKGS+=,com.qnx.qnx800.target.driver.virtio
PKGS+=,com.qnx.qnx800.target.driver.virtio.devb
PKGS+=,com.qnx.qnx800.target.net.devsvirtio
if [ ! -e "$QNX_HOME_DIR/qnx800/target/qnx/aarch64le/boot/sys/startup-qemu-virt" ]; then
    qnx_docker -- "$C_HOME/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt" \
        "@$C_HOME/.qnx/myqnx.opts" -destination "$C_HOME/qnx800" -installPackage "$PKGS"
fi

# 2. ssh key and config
if [ ! -f "$SSH_KEY" ]; then
    ssh-keygen -q -t ed25519 -N '' -C qnx-vm -f "$SSH_KEY"
fi
sed -e "s|@SSH_KEY@|$SSH_KEY|" -e "s|@SSH_PORT@|$QNX_VM_SSH_PORT|" \
    "$HOST_DIR/ssh/config.template" > "$SSH_CONFIG"

# 3. image. --cpu is limited to 4 by mkqnximage. --sshd-pregen bakes the sshd
# host keys into the image (needs ssh-keygen in the container).
mkdir -p "$QNX_VM_DIR"
vm=$(to_container_path "$QNX_VM_DIR")
pub=$(to_container_path "$SSH_KEY.pub")
qnx_docker -w "$vm" -- bash -c "source ~/qnx800/qnxsdp-env.sh >/dev/null && \
    mkqnximage --noprompt --type=qemu --arch=aarch64le --cpu=4 --ram=2G \
        --data-size=1024 --hostname=qnxmpc --ssh-ident=$pub --sshd-pregen=yes --build"
ls -l "$QNX_VM_DIR/output/ifs.bin" "$QNX_VM_DIR/output/disk-qemu.vmdk"
echo "next: host/macos/run-qemu.sh -d"
