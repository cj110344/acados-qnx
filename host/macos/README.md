# Reproducing the build and the tests on an Apple Silicon Mac

Everything QNX runs in an x86_64 Linux container (QNX host tools are x86_64
Linux binaries) under colima + Rosetta; the QNX 8.0 target is an aarch64le
QEMU virtual machine built with `mkqnximage`.

All scripts read `env.sh`. Defaults you may override with environment
variables: `QNX_HOME_DIR` (container home: QSC, `~/.qnx`, SDP; default
`../qnx-home` next to the repository), `QNX_VM_DIR` (default `out/qnx-vm`),
`QNX_VM_SSH_PORT` (default 2222).

## Prerequisites

```sh
brew install colima docker qemu cmake
```

You need a myQNX account with a QNX SDP 8.0 license key (for example the free
non-commercial license) and the QNX Software Center Linux installer
(`qnx-setup-<version>-linux.run`) from qnx.com.

## Steps (from the repository root)

```sh
# 1. colima (aarch64 VM + Rosetta), qnx-dev image, QNX Software Center
host/macos/setup.sh ~/Downloads/qnx-setup-2.0.4-202501021438-linux.run

# 2. QNX SDP 8.0 (~3.6 GB). Prompts for your myQNX login (stored only in
#    $QNX_HOME_DIR/.qnx/myqnx.opts, mode 600) and the license key
#    (or set QNX_LICENSE_KEY).
host/macos/install-sdp800.sh

# 3. cross-build acados + demo + tests for aarch64 (two BLASFEO variants)
host/macos/run.sh ./build.sh aarch64
host/macos/run.sh env BLASFEO_TARGET=GENERIC OUT=out/aarch64-GENERIC ./build.sh aarch64

# 4. QNX 8.0 aarch64le QEMU image (installs the qemuvirt/virtio packages,
#    creates an ssh key in host/macos/ssh/, runs mkqnximage)
host/macos/make-qnx-vm.sh

# 5. boot it in the background and run the tests on it
host/macos/run-qemu.sh -d
host/macos/deploy-and-test.sh          # output also in logs/
```

Log in to the VM with `ssh -F host/macos/ssh/config qnxvm-root` (root) or
`qnxvm` (qnxuser). Stop it with `host/macos/run-qemu.sh -k`.

## Notes

- **Fixed container identity.** Activated QNX license keys are tied to the
  host identity, so every container that uses `~/.qnx` is started with the same
  hostname and MAC address (`env.sh`).
- **Emulated target.** QEMU's HVF accelerator cannot be used: HVF offers only
  a GICv3, on which QNX 8.0 `startup-qemu-virt` stops at an assertion in
  `gic_v3.c`. The VM runs under TCG (GICv2, Cortex-A57), so its timings are
  only comparable with each other, and `deploy-and-test.sh` runs
  `run-on-target.sh` with `ALLOW_MISSES=1` (deadline misses are reported as a
  warning; set `ALLOW_MISSES=0` to make them fail).
- **macOS file system.** `$QNX_HOME_DIR` is on case-insensitive APFS;
  `qnxsoftwarecenter_clt -verifyInstallation` reports ~560 "UnexpectedFile"
  entries in `target/qnx/usr/share/terminfo` (names differing only in case).
  This does not affect building.
