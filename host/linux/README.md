# Running the x86_64 QNX target on a Linux KVM host (Ubuntu 24.04 / WSL2)

The QNX SDP is installed and used only on the build machine (see
[host/macos](../macos/README.md)); the Linux host only boots the prebuilt QNX
8.0 x86_64 image under KVM and runs the tests. With KVM the guest runs at
near-native speed, so unlike the emulated aarch64 VM its real-time numbers
are meaningful.

## Requirements

```sh
sudo apt install qemu-system-x86 openssh-client
ls -l /dev/kvm                       # must exist
sudo usermod -aG kvm "$USER"          # then log in again
```

On WSL2, `/dev/kvm` is available when nested virtualization is enabled
(default on Windows 11 with WSL 2.x; `nestedVirtualization=true` under
`[wsl2]` in `%UserProfile%\.wslconfig`).

## The bundle

`host/macos/make-x86-bundle.sh` on the build machine produces
`dist/qnx-x86-bundle.tar.gz`:

```
qnx-x86-bundle/
  run-qemu-kvm.sh  deploy-and-test.sh  common.sh  README.md
  vm/output/       ifs.bin, disk-qemu(.vmdk), options  (mkqnximage, x86_64)
  bin/X64_INTEL_HASWELL/  bin/GENERIC/   target binaries + run-on-target.sh
  ssh/qnxvm_ed25519(.pub)  key whose public half is built into the image
```

The private key only gives access to this throwaway VM, which listens on
127.0.0.1 only.

## Steps

```sh
tar xzf qnx-x86-bundle.tar.gz && cd qnx-x86-bundle
./run-qemu-kvm.sh -d          # boots in a few seconds; QEMU_SMP=8 by default
./deploy-and-test.sh          # both builds; logs in logs/
./run-qemu-kvm.sh -k          # stop
```

Log in with
`ssh -p 2223 -i ssh/qnxvm_ed25519 -o StrictHostKeyChecking=no root@127.0.0.1`.

`deploy-and-test.sh` treats deadline misses as failures (`ALLOW_MISSES=0`),
because under KVM they are real. The guest still shares the CPU with the host:
for the cleanest latency numbers keep the host otherwise idle, and on hybrid
CPUs (for example 12th-gen Intel) consider pinning QEMU to performance cores,
e.g. `taskset -c 0-7 ./run-qemu-kvm.sh -d`.

`QEMU_ACCEL=tcg ./run-qemu-kvm.sh -d` boots without KVM (any OS with
`qemu-system-x86_64`, including macOS) for a functional smoke test.
