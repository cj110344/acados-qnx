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
an x86_64 container and the QNX target in QEMU.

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
./cpuload -n 4 -p 30 &         # load every core below the controller priority
```

## Results

Measured on QEMU (TCG emulation of 4 Cortex-A57 cores on an Apple M4), QNX 8.0,
`run-on-target.sh`:

| | `ARMV8A_ARM_CORTEX_A57` | `GENERIC` |
|---|---|---|
| `blasfeo_check` | all OK, max rel. error 5.2e-15 | all OK, max rel. error 6.0e-15 |
| `mpc_bench` swing-up, 4 × 250 solves | 4/4 upright, 0 solver errors | 4/4 upright, 0 solver errors |
| solve time median / p99 | 2.32 ms / 17.5 ms | 2.49 ms / 19.9 ms |
| 20 ms loop, 501 cycles, deadline misses | 4 | 11 |

These timings come from instruction-by-instruction emulation, so only the
comparison between the two columns means anything; the tail latencies are the
emulator's host scheduling. For reference, the same solver on a native x86_64
Linux host (AVX2 kernels) solves in 0.13 ms median.

## Regenerating the MPC code

`demo/generated/` is plain C99 produced by acados' Python interface on the
development host; the target needs no Python. To change the model or the
weights, edit [`demo/gen/generate.py`](demo/gen/generate.py) and run it in an
environment with `acados_template` installed.

## License

The code in this repository is released under the BSD 2-Clause license, the
same as acados. acados, BLASFEO and HPIPM are fetched at build time and keep
their own licenses.
