#!/bin/bash
# Package the x86_64 QNX VM image, both x86_64 builds and the Linux run
# scripts into dist/qnx-x86-bundle.tar.gz (outside the repository) for a Linux
# KVM host; see host/linux/README.md. Prerequisites:
#   host/macos/run.sh ./build.sh x86_64
#   host/macos/run.sh env BLASFEO_TARGET=GENERIC HPIPM_TARGET=GENERIC OUT=out/x86_64-GENERIC ./build.sh x86_64
#   host/macos/make-qnx-vm.sh --arch x86_64
# The bundle contains the VM's ssh private key (it only opens this local VM).
set -euo pipefail
. "$(dirname "$0")/env.sh"

: "${DIST_DIR:=$REPO_ROOT/../dist}"
mkdir -p "$DIST_DIR"
DIST_DIR=$(cd "$DIST_DIR" && pwd)
stage=$REPO_ROOT/out/x86-bundle-stage   # git-ignored; overwritten on each run
b=$stage/qnx-x86-bundle
mkdir -p "$b/vm/output" "$b/bin" "$b/ssh"

cp "$REPO_ROOT"/host/linux/{run-qemu-kvm.sh,deploy-and-test.sh,common.sh,README.md} "$b/"
o=$QNX_VM_DIR_X86/output
cp "$o/ifs.bin" "$o/disk-qemu" "$o/disk-qemu.vmdk" "$o/options" "$b/vm/output/"
for d in "$REPO_ROOT"/out/x86_64-*/target/bin; do
    name=$(basename "$(dirname "$(dirname "$d")")"); name=${name#x86_64-}
    mkdir -p "$b/bin/$name"
    cp "$d"/* "$b/bin/$name/"
done
cp "$SSH_KEY" "$SSH_KEY.pub" "$b/ssh/"
chmod 600 "$b/ssh/qnxvm_ed25519"
git -C "$REPO_ROOT" rev-parse HEAD > "$b/REVISION"

out=$DIST_DIR/qnx-x86-bundle.tar.gz
COPYFILE_DISABLE=1 tar -C "$stage" -czf "$out" qnx-x86-bundle
ls -l "$out"
shasum -a 256 "$out"
