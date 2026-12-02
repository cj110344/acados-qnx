#!/bin/bash
# Copy each out/aarch64-*/target/bin to /data/mpc-<blasfeo target>/ on the
# running QNX VM and run run-on-target.sh there. Output is saved to
# logs/target-<blasfeo target>-<timestamp>.log in the repository.
#   deploy-and-test.sh                 all out/aarch64-* builds
#   deploy-and-test.sh out/aarch64-GENERIC
# ALLOW_MISSES defaults to 1 here because the VM is emulated (see run-qemu.sh);
# set ALLOW_MISSES=0 to make deadline misses fail the run.
set -euo pipefail
. "$(dirname "$0")/env.sh"
cd "$REPO_ROOT"

ssh_vm() { ssh -F "$SSH_CONFIG" qnxvm-root "$@"; }
ssh_vm true || { echo "QNX VM not reachable: start it with host/macos/run-qemu.sh -d" >&2; exit 1; }

builds=("$@")
[ ${#builds[@]} -eq 0 ] && builds=(out/aarch64-*)
mkdir -p logs
rc=0
for b in "${builds[@]}"; do
    [ -d "$b/target/bin" ] || { echo "skip $b: no target/bin" >&2; continue; }
    name=$(basename "$b"); name=${name#aarch64-}
    dir=/data/mpc-$name
    log=logs/target-$name-$(date +%Y%m%d-%H%M%S).log
    echo "== $b -> $dir"
    ssh_vm "mkdir -p $dir"
    scp -q -F "$SSH_CONFIG" "$b"/target/bin/* "qnxvm-root:$dir/"
    ssh_vm "cd $dir && ALLOW_MISSES=${ALLOW_MISSES:-1} ./run-on-target.sh" 2>&1 | tee "$log" || rc=1
    echo "saved $log"
done
exit $rc
