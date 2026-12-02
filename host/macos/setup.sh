#!/bin/bash
# One-time host setup on an Apple Silicon Mac:
#   1. start a colima VM with Rosetta so linux/amd64 containers run natively fast
#   2. build the qnx-dev Docker image with your UID/GID
#   3. install the QNX Software Center (QSC) into $QNX_HOME_DIR/qnx
#
# Usage: host/macos/setup.sh <path to qnx-setup-*-linux.run>
# The QSC Linux installer is downloaded from qnx.com after signing in to myQNX.
set -euo pipefail
. "$(dirname "$0")/env.sh"

INSTALLER=${1:-}
if [ -z "$INSTALLER" ] || [ ! -f "$INSTALLER" ]; then
    echo "usage: $0 <qnx-setup-*-linux.run>" >&2
    exit 2
fi

# 1. colima: an aarch64 VM using Apple's Virtualization.framework with Rosetta
# for x86_64 binaries. (--arch x86_64 with --vm-type vz is not possible: vz
# only runs the host architecture; Rosetta handles linux/amd64 containers.)
if ! colima status >/dev/null 2>&1; then
    colima start --arch aarch64 --vm-type vz --vz-rosetta \
        --cpu "${COLIMA_CPUS:-6}" --memory "${COLIMA_MEMORY_GB:-8}" --disk "${COLIMA_DISK_GB:-60}"
fi
arch=$(docker run --rm --platform linux/amd64 ubuntu:24.04 uname -m)
[ "$arch" = x86_64 ] || { echo "linux/amd64 containers report $arch, expected x86_64" >&2; exit 1; }

# 2. image
docker build --platform linux/amd64 -t "$QNX_DEV_IMAGE" \
    --build-arg USER_UID="$(id -u)" --build-arg USER_GID="$(id -g)" "$HOST_DIR"

# 3. QSC (a makeself archive; its start.sh accepts --agree, --disable-auto-start
# and --target). --agree accepts the QNX Development License Agreement shown in
# qnxsoftwarecenter/license.txt; read it first.
if [ -x "$QNX_HOME_DIR/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt" ]; then
    echo "QSC already installed in $QNX_HOME_DIR/qnx"
else
    mkdir -p "$REPO_ROOT/out"
    cp "$INSTALLER" "$REPO_ROOT/out/qnx-setup.run"
    qnx_docker -- bash "$C_REPO/out/qnx-setup.run" --nox11 -- \
        --agree --disable-auto-start --target "$C_HOME/qnx"
fi
qnx_docker -- "$C_HOME/qnx/qnxsoftwarecenter/qnxsoftwarecenter_clt" -version
echo "next: host/macos/install-sdp800.sh"
