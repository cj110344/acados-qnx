# Common settings for the macOS host scripts. Sourced, not executed.
# Every value can be overridden from the environment.

HOST_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO_ROOT=$(cd "$HOST_DIR/../.." && pwd)

# Persistent home directory of the container user. It holds the QNX Software
# Center (~/qnx), its configuration and licenses (~/.qnx) and the SDP (~/qnx800).
# Default: a sibling of the repository, so the repository itself never
# contains SDP files, credentials or license data.
: "${QNX_HOME_DIR:=$REPO_ROOT/../qnx-home}"
mkdir -p "$QNX_HOME_DIR"
QNX_HOME_DIR=$(cd "$QNX_HOME_DIR" && pwd)

# Docker image (linux/amd64, runs under Rosetta on Apple Silicon)
: "${QNX_DEV_IMAGE:=qnx-dev}"

# Fixed container identity. Activated QNX license keys are bound to a host
# identity; Docker gives every container a new random hostname and MAC address,
# which could make an activation look like a new machine on each run. Every
# container that touches ~/.qnx is therefore started with the same values.
: "${QNX_DEV_HOSTNAME:=qnx-dev}"
: "${QNX_DEV_MAC:=02:42:ac:11:00:42}"

# QEMU virtual machine (built by make-qnx-vm.sh, inside the git-ignored out/)
: "${QNX_VM_DIR:=$REPO_ROOT/out/qnx-vm}"
: "${QNX_VM_SSH_PORT:=2222}"
: "${QNX_VM_DIR_X86:=$REPO_ROOT/out/qnx-vm-x86_64}"
SSH_KEY=$HOST_DIR/ssh/qnxvm_ed25519
SSH_CONFIG=$HOST_DIR/ssh/config

# Paths as seen inside the container
C_REPO=/work
C_HOME=/home/dev

# Path of a host directory under the repository as seen in the container
to_container_path() {
    case "$1" in
    "$REPO_ROOT"*) echo "$C_REPO${1#"$REPO_ROOT"}" ;;
    "$QNX_HOME_DIR"*) echo "$C_HOME${1#"$QNX_HOME_DIR"}" ;;
    *) echo "path $1 is not under $REPO_ROOT or $QNX_HOME_DIR" >&2; return 1 ;;
    esac
}

# qnx_docker [docker run options...] -- command...
# Runs a command in the qnx-dev container with the repository at /work and
# QNX_HOME_DIR as the user's home directory.
qnx_docker() {
    local opts=()
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do opts+=("$1"); shift; done
    [ "${1:-}" = "--" ] && shift
    docker run --rm --platform linux/amd64 \
        --hostname "$QNX_DEV_HOSTNAME" --mac-address "$QNX_DEV_MAC" \
        -v "$REPO_ROOT":$C_REPO -v "$QNX_HOME_DIR":$C_HOME -w $C_REPO \
        ${opts[@]+"${opts[@]}"} "$QNX_DEV_IMAGE" "$@"
}
