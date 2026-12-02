#!/bin/bash
# Copy each build's binaries to /data/mpc-<name>/ on the running x86_64 QNX VM
# and run run-on-target.sh there; output saved to logs/target-<name>-<time>.log.
#   deploy-and-test.sh                  all builds (bundle: bin/*; repo: out/x86_64-*/target/bin)
#   deploy-and-test.sh bin/GENERIC
# Under KVM the timings are meaningful, so deadline misses fail the run by
# default here (ALLOW_MISSES=0); set ALLOW_MISSES=1 to report them as warnings.
set -euo pipefail
. "$(dirname "$0")/common.sh"
read -r -a SSHO <<<"$(ssh_opts)"
ssh_vm() { ssh "${SSHO[@]}" -p "$QNX_VM_SSH_PORT" root@127.0.0.1 "$@"; }
ssh_vm true || { echo "QNX VM not reachable: start it with run-qemu-kvm.sh -d" >&2; exit 1; }

builds=("$@")
[ ${#builds[@]} -eq 0 ] && builds=("${DEFAULT_BUILDS[@]}")
mkdir -p "$LOG_DIR"
rc=0
for b in "${builds[@]}"; do
    [ -x "$b/run-on-target.sh" ] || { echo "skip $b: no binaries" >&2; continue; }
    case "$b" in
    */target/bin) name=$(basename "$(dirname "$(dirname "$b")")"); name=${name#x86_64-} ;;
    *) name=$(basename "$b") ;;
    esac
    dir=/data/mpc-$name
    log=$LOG_DIR/target-x86_64-$name-$(date +%Y%m%d-%H%M%S).log
    echo "== $b -> $dir"
    ssh_vm "mkdir -p $dir"
    scp -q "${SSHO[@]}" -P "$QNX_VM_SSH_PORT" "$b"/* "root@127.0.0.1:$dir/"
    ssh_vm "cd $dir && ALLOW_MISSES=${ALLOW_MISSES:-0} ./run-on-target.sh" 2>&1 | tee "$log" || rc=1
    echo "saved $log"
done
exit $rc
