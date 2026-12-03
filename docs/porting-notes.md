# Porting notes: acados v0.6.1 on QNX SDP 8.0

This page records every change needed to build and run acados on QNX 8.0,
why it was needed, and whether it belongs upstream.

## Starting point

acados already contains toolchain files for QNX 6.5 (for dSPACE targets).
They build BLASFEO with `TARGET=GENERIC` only, so the hand-written kernels,
which are the main reason to use BLASFEO, were never used on QNX.

## 1. BLASFEO assembly kernels need an OS macro (patch 0001, upstream candidate)

BLASFEO's `.S` files and some C kernels choose symbol directives
(`.type`, `.size`, leading underscore or not), function prologues and
Windows-specific register saving with `OS_LINUX`, `OS_MAC` or
`OS_WINDOWS`. `CMakeLists.txt` sets the macro from `CMAKE_SYSTEM_NAME`, and
QNX matched none of the cases, so the kernels were assembled with empty
entry macros and the build failed (first error in `kernel_align_x64.S` on
x86_64).

QNX Neutrino 7/8 is an ELF platform. On x86_64 it uses the System V AMD64
calling convention, on aarch64 the AAPCS64, both identical to Linux.
Defining `OS_LINUX` for QNX is therefore exact, not a workaround.

Verified: with the patch, `blasfeo_check` passes on QNX 8.0 aarch64
(`ARMV8A_ARM_CORTEX_A57`), and the x86_64 Haswell kernels pass the same
check when built through the QNX code path on a Linux host.

## 2. ARMv8 kernel includes a generated header by a source path (patch 0002, upstream bug)

`kernel/armv8a/kernel_dgetrf_pivot_lib4.c` contains
`#include "../../include/blasfeo_target.h"`. The Makefile build writes that
header into the source tree; the CMake build writes it into the build tree
and adds that directory to the include path. Any CMake build of an `ARMV8A_*`
target, on any OS, fails. The patch uses `#include <blasfeo_target.h>` like
the other kernels.

## 3. CPU auto-detection cannot cross-compile

`X64_AUTOMATIC` and `ARMV8A_AUTOMATIC` use `try_run` to probe the CPU.
A cross-compiler cannot run its output, so `build.sh` always sets
`BLASFEO_TARGET` (and `HPIPM_TARGET`) explicitly. No patch: this is the
expected way to cross-compile BLASFEO.

## 4. Toolchain files

`cmake/qnx800-{aarch64,x86_64}.cmake` use CMake's built-in `QNX` platform
(`CMAKE_SYSTEM_NAME QNX`, available in CMake 3.28's `Platform/QNX.cmake`),
the SDP's `nto<arch>-gcc`/`g++`/`ar`/`ranlib`/`strip` (GCC 12.2 in SDP 8.0),
and `$QNX_TARGET` plus `$QNX_TARGET/<arch>` as find roots.

Because the toolchain restricts library lookup to the find roots
(`CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY`), the demo and the tests locate the
acados install prefix with `NO_CMAKE_FIND_ROOT_PATH`; otherwise CMake looks
for it under `$QNX_TARGET` and fails.

## 5. Static linking order

`libacados.a` references OSQP and DAQP when acados is configured with them,
so the demo links `libacados.a`, `libhpipm.a`, `libqpOASES_e.a`,
`libosqpstatic.a`, `libdaqpstat.a`, then `libblasfeo.a` and `libm`.

## 6. QNX 8 resource manager types

In QNX 8.0 `RESMGR_OCB_T` defaults to `void` unless an application defines
it before including `<sys/resmgr.h>`. The default iofunc layer still
passes an `iofunc_ocb_t`, so `/dev/mpc` casts to `iofunc_ocb_t *` to read and
advance the offset.

## Things that needed no change

- acados core, HPIPM, OSQP, DAQP and qpOASES compile unmodified with GCC 12
  for QNX.
- The generated solver code (CasADi functions and the acados C interface)
  is plain C99.
- `timer_create` with a `SIGEV_PULSE` event, `name_attach`/`name_open` and
  `MsgSend` behaved as documented on QNX 8.0.

## Test matrix

| Target | BLASFEO | Where | blasfeo_check | mpc_bench | RT loop |
|---|---|---|---|---|---|
| QNX 8.0 x86_64 | X64_INTEL_HASWELL | QEMU KVM, i7-12700K (WSL2), 8 vCPUs | pass | 4/4 upright, median 101 µs | 0 misses / 501; 0 / 3001 under SCHED_FIFO 30 load |
| QNX 8.0 x86_64 | GENERIC | QEMU KVM, i7-12700K (WSL2), 8 vCPUs | pass | 4/4 upright, median 121 µs | 0 misses / 501 |
| QNX 8.0 aarch64le | ARMV8A_ARM_CORTEX_A57 | QEMU virt, TCG, 4 × A57 | pass | 4/4 upright | 4–6 misses / 501 (emulator jitter); reset after SCHED_FIFO 70 starvation: upright in 2–3 s, 3/3 |
| QNX 8.0 aarch64le | GENERIC | QEMU virt, TCG, 4 × A57 | pass | 4/4 upright | 11 misses / 501 (emulator jitter) |
| Linux x86_64 (QNX code path via patch) | X64_INTEL_HASWELL | native | pass | upright | 0 misses (POSIX build) |
