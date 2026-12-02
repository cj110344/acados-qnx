# Shared by run-qemu-kvm.sh and deploy-and-test.sh. Sourced, not executed.
# Works both inside the repository (host/linux/) and inside the unpacked
# x86_64 bundle made by host/macos/make-x86-bundle.sh (files at the top level).

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
if [ -d "$HERE/vm/output" ]; then            # bundle layout
    : "${QNX_VM_DIR:=$HERE/vm}"
    SSH_DIR=$HERE/ssh
    DEFAULT_BUILDS=("$HERE"/bin/*)
    LOG_DIR=$HERE/logs
else                                          # repository layout
    REPO_ROOT=$(cd "$HERE/../.." && pwd)
    : "${QNX_VM_DIR:=$REPO_ROOT/out/qnx-vm-x86_64}"
    SSH_DIR=$REPO_ROOT/host/macos/ssh
    DEFAULT_BUILDS=("$REPO_ROOT"/out/x86_64-*/target/bin)
    LOG_DIR=$REPO_ROOT/logs
fi
: "${QNX_VM_SSH_PORT:=2223}"
SSH_KEY=$SSH_DIR/qnxvm_ed25519

ssh_opts() {
    echo -i "$SSH_KEY" -o IdentitiesOnly=yes -o StrictHostKeyChecking=no \
        -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR
}
