# acados on QNX 8.0: real-time nonlinear MPC

This repository ports [acados](https://github.com/acados/acados) v0.6.1, the
embedded optimal-control solver suite, to **QNX Software Development Platform
8.0**, together with its linear-algebra and QP stack (BLASFEO with hand-written
assembly kernels, HPIPM, OSQP, DAQP, qpOASES). On top of the port it ships a
hard-real-time nonlinear MPC demo that swings up and balances a cart-pole using
QNX-native mechanisms: message passing between a plant process and a
controller process, a timer that delivers pulses, `SCHED_FIFO` priorities and a
resource manager that exposes live latency statistics as `/dev/mpc`.

```
            name_open()/MsgSend()                       timer_create(SIGEV_PULSE)
 ┌──────────────────────┐  CP_APPLY(u) ──►  ┌──────────────────┐   every 20 ms
 │ mpc_controller       │ ◄── x(t), t       │ cartpole_plant   │
 │  SCHED_FIFO 60       │                   │  RK4 physics     │
 │  acados SQP-RTI      │                   │  ASCII view      │
 │  HPIPM + BLASFEO     │                   └──────────────────┘
 │  resmgr: /dev/mpc ◄──┼── cat /dev/mpc      (latency histogram)
 └──────────────────────┘    echo kick > /dev/mpc
```

## What was needed to port it

| Problem on QNX 8.0 | Fix |
|---|---|
| BLASFEO's assembly kernels select symbol directives and prologues with `OS_LINUX`/`OS_MAC`/`OS_WINDOWS`. With `CMAKE_SYSTEM_NAME=QNX` none is defined and every `.S` file fails to assemble, so only the slow `GENERIC` target was usable (acados' existing QNX 6.5 toolchains are GENERIC-only). | [`patches/0001`](patches/0001-blasfeo-cmake-treat-QNX-as-ELF-SysV-like-Linux.patch): QNX uses ELF with the System V (x86_64) and AAPCS64 (aarch64) ABIs, the same as Linux, so the Linux code paths apply. This enables `X64_INTEL_HASWELL`, `ARMV8A_ARM_CORTEX_A57` and the other optimized targets. |
| BLASFEO `ARMV8A` builds with CMake fail on any OS: `kernel_dgetrf_pivot_lib4.c` includes `blasfeo_target.h` by a source-relative path, but CMake generates the header in the build directory. | [`patches/0002`](patches/0002-blasfeo-armv8a-include-generated-target-header.patch) (upstream bug, independent of QNX). |
| `X64_AUTOMATIC`/`ARMV8A_AUTOMATIC` detect the CPU with `try_run`, which cannot run when cross-compiling. | `build.sh` always passes an explicit `BLASFEO_TARGET`. |
| QNX toolchain specifics: the compilers are `nto<arch>-gcc`, libraries live under `$QNX_TARGET/<arch>`, and `CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY` hides an install prefix outside the sysroot. | [`cmake/qnx800-*.cmake`](cmake/) toolchain files; the demo finds acados with `NO_CMAKE_FIND_ROOT_PATH`. |
| `RESMGR_OCB_T` is `void` in QNX 8 unless redefined before `<sys/resmgr.h>`. | The resource manager casts to `iofunc_ocb_t *`. |

Details and the reasoning behind each patch: [docs/porting-notes.md](docs/porting-notes.md).

## Quick start

You need QNX SDP 8.0 (a free non-commercial license is available from
[qnx.com](https://www.qnx.com/products/everywhere/)) on an x86_64 Linux or
Windows host. On an Apple Silicon Mac, [host/macos](host/macos/) runs the SDP in
an x86_64 container and the QNX target in QEMU; [host/linux](host/linux/)
runs the x86_64 target with KVM on Linux or WSL2.

```sh
source ~/qnx800/qnxsdp-env.sh
./build.sh aarch64          # or: ./build.sh x86_64
# copy out/aarch64-ARMV8A_ARM_CORTEX_A57/target/bin/* to the target, then on QNX:
./run-on-target.sh
```

`build.sh` fetches acados v0.6.1 with its submodules, applies the patches,
builds static libraries, then the demo and the tests. Choose the BLASFEO kernel
set with `BLASFEO_TARGET=` (defaults: `X64_INTEL_HASWELL` on x86_64,
`ARMV8A_ARM_CORTEX_A57` on aarch64, `GENERIC` for plain C).

The step-by-step tutorial, from an empty machine to a balancing pendulum on QNX,
is in [docs/tutorial.md](docs/tutorial.md).

## Programs

| Binary | What it does |
|---|---|
| `blasfeo_check` | Compares the optimized BLASFEO routines (`dgemm_nt`, `dpotrf_l`, `dtrsm_rltn`, `dgetrf_rp`, `dgemv_n`) with BLASFEO's reference implementation for sizes 1 to 75. Proves the assembly kernels are correct on the target. |
| `mpc_bench` | Closed-loop swing-up without a timer: solve-time distribution and a check that the pendulum ends upright. |
| `cartpole_plant` | The simulated cart-pole (RK4), a QNX message-passing server registered with `name_attach("cartpole")`. Draws the cart-pole in the terminal. |
| `mpc_controller` | The 20 ms real-time MPC loop: timer pulse, `MsgSend` to the plant, acados solve, latency statistics, `/dev/mpc`. |
| `cpuload` | Busy threads at a chosen priority, to show that a `SCHED_FIFO` controller keeps its deadlines under load. |

```sh
./cartpole_plant &             # draws the pendulum
./mpc_controller -k 5,10 &     # swing-up, taps on the pole at 5 s and 10 s
cat /dev/mpc                   # live wake-up / solve / response histograms
echo kick > /dev/mpc           # tap the pole from the shell
./cpuload -n 8 -p 30 -t 10     # load every core below the controller priority
```

## Results

**x86_64, hardware virtualization.** QNX 8.0 x86_64 in QEMU with KVM
(`-cpu host`, 8 vCPUs) on an Intel Core i7-12700K under WSL2,
`host/linux/deploy-and-test.sh`, control period 20 ms:

| | `X64_INTEL_HASWELL` (AVX2/FMA) | `GENERIC` |
|---|---|---|
| `blasfeo_check` | all OK, max rel. error 1.4e-14 | all OK |
| `mpc_bench` swing-up, 4 × 250 solves | 4/4 upright | 4/4 upright |
| solve time median / p99 / max | 101 / 762 / 920 µs | 121 / 952 / 1462 µs |
| 10 s loop, 501 cycles: deadline misses | **0** | **0** |
| response time p99 / max | 1218 / 1449 µs | 1448 / 1604 µs |

Under load (`X64_INTEL_HASWELL`, `cpuload` busy threads on all 8 vCPUs):

| Load | Cycles | Misses | Response p99 / max |
|---|---|---|---|
| none, 10 s | 501 | 0 | 1024 / 1261 µs |
| 8 threads at `SCHED_FIFO` 30 (below the controller), 60 s | 3001 | **0** | 1218 / 3093 µs |
| 8 threads at `SCHED_FIFO` 70 (above the controller), 10 s | 1 of 500 ran | 499 | controller starved, recovers afterwards |

The worst response under load is about 15% of the 20 ms deadline. The
wake-up latency (about 0.4 ms on average) is dominated by the nested
virtualization timer path of WSL2, not by QNX; on bare hardware expect it to
be much lower.

**aarch64, emulation.** QNX 8.0 aarch64 in QEMU TCG (4 emulated Cortex-A57
cores on an Apple M4): `blasfeo_check` passes for `ARMV8A_ARM_CORTEX_A57`
(max rel. error 5.2e-15) and `GENERIC`, the swing-up succeeds 4/4 with both,
and the median solve takes 2.3 ms vs 2.5 ms. Emulation adds 15–25 ms host
scheduling spikes, so the real-time loop shows a few misses there
(`ALLOW_MISSES=1`); it proves functional correctness on ARM, not timing.

## Regenerating the MPC code

`demo/generated/` is plain C99 produced by acados' Python interface on the
development host; the target needs no Python. To change the model or the
weights, edit [`demo/gen/generate.py`](demo/gen/generate.py) and run it in an
environment with `acados_template` installed.

## License

The code in this repository is released under the BSD 2-Clause license, the
same as acados. acados, BLASFEO and HPIPM are fetched at build time and keep
their own licenses.
