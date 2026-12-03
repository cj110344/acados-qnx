# Tutorial: real-time nonlinear MPC on QNX 8.0 with acados

In this tutorial you build an embedded optimal-control solver for QNX
SDP 8.0, check that its hand-optimized math kernels compute correct results
on the target, and run a 50 Hz model predictive controller that swings a
pendulum up and keeps it balanced, as a real-time QNX application.

You will learn:

- how to cross-compile a CMake project that has assembly kernels for QNX 8.0;
- why a numeric library needs to be told which ABI QNX uses, and how to
  verify the result on the target;
- how to structure a periodic control loop with QNX timers, pulses and
  message passing;
- how to expose live diagnostics from a running process with a resource
  manager, so that `cat` and `echo` become your debugging tools.

**Time:** about 1 hour, plus about 30 minutes to install the SDP.

**You need:**

- QNX SDP 8.0. The free non-commercial license from
  [qnx.com/products/everywhere](https://www.qnx.com/products/everywhere/) is enough.
- A host the SDP supports (x86_64 Ubuntu 22.04/24.04 or Windows 11), or an
  Apple Silicon Mac with the container setup in [host/macos](../host/macos/).
- A QNX 8.0 target: a QEMU virtual machine made with `mkqnximage`, or a board
  such as a Raspberry Pi 4 running QNX 8.0.
- `git`, `cmake` 3.16 or newer.

---

## 1. Understand what you are building

acados solves *optimal control problems*: given a model of a system, a cost
and constraints, it finds the sequence of inputs that drives the system best
over a short future horizon. Re-solving this problem every sampling period
with the newest measured state is *model predictive control* (MPC).

The demo controls a cart-pole: a 1 kg cart on a rail with a 0.8 m pendulum.
Starting from hanging down, the controller must swing the pendulum up and
balance it, pushing the cart with at most 80 N. The MPC looks 0.8 s ahead,
split into 40 steps of 20 ms, and acados solves one sequential quadratic
programming iteration per period (SQP-RTI). Each iteration is a structured QP
that HPIPM solves, and HPIPM spends most of its time in small dense matrix
operations from BLASFEO.

That is why the port is about more than recompiling. BLASFEO is fast because
of its assembly kernels, written separately for each CPU family, and those
are the part that does not build on QNX out of the box.

## 2. Install the SDP and set up the environment

Install SDP 8.0 with the QNX Software Center, then load its environment in
every shell you build from:

```sh
source ~/qnx800/qnxsdp-env.sh
echo $QNX_HOST $QNX_TARGET
which ntoaarch64-gcc ntox86_64-gcc
```

On an Apple Silicon Mac the SDP host tools cannot run natively. Follow
[host/macos/README.md](../host/macos/README.md): it installs the Software
Center in an x86_64 Linux container (Rosetta) and keeps the SDP on the Mac
disk, so every later step in this tutorial runs inside that container.

## 3. Get the code

```sh
git clone https://github.com/cj110344/acados-qnx.git
cd acados-qnx
```

The repository holds only what is QNX-specific: two patches, two CMake
toolchain files, the build script, the demo and the tests. `build.sh`
downloads acados v0.6.1 and its submodules into `third_party/`.

## 4. Look at the toolchain file

Open [`cmake/qnx800-aarch64.cmake`](../cmake/qnx800-aarch64.cmake). Three
settings matter:

```cmake
set(CMAKE_SYSTEM_NAME QNX)                       # CMake's built-in QNX platform
set(CMAKE_C_COMPILER ${QNX_HOST}/usr/bin/ntoaarch64-gcc)
set(CMAKE_FIND_ROOT_PATH ${QNX_TARGET} ${QNX_TARGET}/aarch64le)
```

`CMAKE_SYSTEM_NAME QNX` makes CMake and every project's `CMakeLists.txt`
see the target as QNX. Keep that in mind for the next step.

The `nto<arch>-gcc` drivers are the GCC 12 compilers shipped in the SDP.
You can also use `qcc -Vgcc_ntoaarch64le`; the GCC drivers are simpler to
use with CMake because they behave like any cross GCC.

## 5. Why BLASFEO fails, and the one-line reason it can be fixed

Try the build without the patch to see the problem (optional):

```sh
git clone --depth 1 --branch v0.6.1 --recurse-submodules --shallow-submodules \
    https://github.com/acados/acados.git /tmp/acados-unpatched
cmake -S /tmp/acados-unpatched -B /tmp/b \
    -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/qnx800-aarch64.cmake \
    -DBLASFEO_TARGET=ARMV8A_ARM_CORTEX_A57
cmake --build /tmp/b 2>&1 | grep -m3 error
```

The assembly files fail. Every BLASFEO `.S` file starts like this:

```c
#if defined(OS_LINUX)
    #define GLOB_FUN_START(NAME) .globl NAME; .type NAME, %function; NAME:
#elif defined(OS_MAC)
    #define GLOB_FUN_START(NAME) .globl _ ## NAME; _ ## NAME:
#elif defined(OS_WINDOWS)
    ...
#endif
```

BLASFEO's CMake defines `OS_LINUX` only when `CMAKE_SYSTEM_NAME` is
`Linux`. On QNX nothing is defined, so the function entry macros are empty.

What the `OS_*` macro really selects is the object format and the calling
convention. QNX Neutrino uses ELF objects, the System V AMD64 ABI on x86_64
and the AAPCS64 on aarch64, exactly like Linux. So the correct fix is to
treat QNX like Linux for these kernels, which is all that
[`patches/0001`](../patches/0001-blasfeo-cmake-treat-QNX-as-ELF-SysV-like-Linux.patch) does:

```cmake
if(CMAKE_SYSTEM_NAME MATCHES "QNX")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -DOS_LINUX")
	set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} -DOS_LINUX")
endif()
```

With it, the optimized BLASFEO targets build for QNX. This repository has
tested `X64_INTEL_HASWELL` (x86_64) and `ARMV8A_ARM_CORTEX_A57` (aarch64);
the other targets use the same macros. Before, only `GENERIC` (plain C) was
usable, which is what acados' existing QNX 6.5 toolchain files use.

[`patches/0002`](../patches/0002-blasfeo-armv8a-include-generated-target-header.patch)
fixes an unrelated upstream bug that breaks any CMake build of the ARMv8
kernels: one file includes the generated `blasfeo_target.h` by a path
relative to the source tree, while CMake writes it to the build tree.

Two more things to know about cross-compiling BLASFEO:

- Do not use `X64_AUTOMATIC` or `ARMV8A_AUTOMATIC`. They detect the CPU by
  running a test program, which cannot work when the compiler produces QNX
  binaries. Name the target explicitly.
- Pick the kernel set closest to the CPU you deploy on (see the target list
  in BLASFEO's `CMakeLists.txt`), and confirm the choice with `blasfeo_check`
  and `mpc_bench` on the target.

## 6. Build everything

```sh
./build.sh aarch64
```

The script applies the patches (it detects patches already applied), then
builds acados as static libraries with HPIPM, OSQP, DAQP and qpOASES, then
the demo and the tests. The result is a directory you can copy to the
target as a whole:

```
out/aarch64-ARMV8A_ARM_CORTEX_A57/target/bin/
    blasfeo_check  mpc_bench  cartpole_plant  mpc_controller  cpuload  run-on-target.sh
```

The binaries are statically linked against acados, so the target needs
nothing besides the QNX C library and `libm`.

Build a plain-C version for comparison:

```sh
BLASFEO_TARGET=GENERIC ./build.sh aarch64
```

## 7. Run on the target

Copy the directory and log in:

```sh
scp -r out/aarch64-ARMV8A_ARM_CORTEX_A57/target/bin root@<target>:/data/mpc
ssh root@<target>
cd /data/mpc
```

### 7.1 Are the optimized kernels correct?

```sh
./blasfeo_check
```

`blasfeo_check` runs each optimized routine against BLASFEO's reference
implementation for every size from 1 to 75, including the awkward sizes
that exercise the kernels' edge cases and offsets, and prints the largest
relative error. Anything above 1e-10 fails. Expect errors around 1e-15:
the optimized kernels sum in a different order, so the last bits differ.

Always run a check like this after porting numeric code. A wrong ABI in an
assembly kernel does not always crash; it can also return plausible wrong
numbers.

### 7.2 Does the controller work?

```sh
./mpc_bench -n 250 -r 4
```

This runs the swing-up four times as fast as possible, without a timer, and
checks that the pendulum ends upright. It prints the distribution of solve
times. The p99 and maximum matter more than the median for a real-time
system: they are what you have to fit in the period.

### 7.3 The real-time loop

Start the plant, then the controller:

```sh
./cartpole_plant &
./mpc_controller -q -t 15 -k 5,10
```

The plant draws the pendulum in your terminal. The controller swings it up
in about two seconds, and at 5 s and 10 s gives the pole a tap that it has
to recover from. `-q` keeps the controller's once-per-second status line out
of the animation (or run the controller in a second ssh session without
`-q`); without `-t` it runs until you press Ctrl-C.

## 8. How the real-time loop uses QNX

Open [`demo/src/mpc_controller.c`](../demo/src/mpc_controller.c) next to
this section.

**Two processes, one message.** The plant and the controller are separate
processes, as a controller and a hardware interface driver would be. The
plant registers a name, the controller finds it:

```c
/* plant */                              /* controller */
att = name_attach(NULL, "cartpole", 0);  coid = name_open("cartpole", 0);
rcvid = MsgReceive(att->chid, &m, ...);  MsgSend(coid, &m, sizeof m, &r, sizeof r);
/* step physics with force m.a */
MsgReply(rcvid, EOK, &r, sizeof r);
```

One `MsgSend` both delivers the new force and returns the new state.
The call is synchronous and the plant server inherits the controller's
priority while it handles the message, so a high-priority controller is
never stuck behind a busy low-priority server.

**The period comes from a timer pulse.** Instead of sleeping, the
controller asks the kernel to send it a pulse every 20 ms:

```c
chid = ChannelCreate(_NTO_CHF_PRIVATE);
coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
SIGEV_PULSE_INIT(&ev, coid, prio, PULSE_TICK, 0);
timer_create(CLOCK_MONOTONIC, &ev, &tid);
timer_settime(tid, TIMER_ABSTIME, &its, NULL);   /* first release on a whole second */
for (;;) {
    MsgReceivePulse(chid, &pulse, sizeof pulse, NULL);
    ...one control cycle...
}
```

The timer is absolute and periodic, so the release times never drift, even
when a cycle runs long. The pulse carries a priority, and the controller
thread runs `SCHED_FIFO` at that priority (60 by default).

**Measuring what matters.** For every cycle the controller records three
latencies against the release time: wake-up (release to running), solve
(acados only) and response (release to new force ready). A response longer
than the period is a deadline miss.

**Diagnostics through the file system.** The controller is also a
resource manager. It registers `/dev/mpc` with `resmgr_attach`, and a
separate low-priority thread answers `read` and `write` messages, so the
standard shell tools talk to the running controller:

```sh
cat /dev/mpc            # latency table and counters
echo kick > /dev/mpc    # tap the pole
echo reset > /dev/mpc   # start the swing-up again
echo clear > /dev/mpc   # reset the statistics
```

Commands only set a flag; the control thread applies it at the start of its
next cycle, so the resource manager can never delay the control loop or
race with it on the plant connection.

## 9. Put the system under load

Keep the controller running in the background
(`./cartpole_plant -q & ./mpc_controller -q &`) and start one busy thread per
CPU, below the controller's priority (`-p` is a `SCHED_FIFO` priority; the
controller runs at 60). Run the load in the foreground with a time limit:
four `SCHED_FIFO` threads on four CPUs also starve your shell and `sshd`,
which run at priority 10, so a background load would leave you without a
prompt until it ends.

```sh
pidin info | grep -c '^Processor'          # number of CPUs
echo clear > /dev/mpc; ./cpuload -n 8 -p 30 -t 10; cat /dev/mpc
```

With KVM on an i7-12700K (8 vCPUs) this gives 0 misses in 500 cycles; a
60 s run gives 0 misses in 3000 cycles with a worst response of 3.1 ms. The
controller keeps its deadlines because the QNX scheduler always runs the
highest-priority ready thread.

Now put the load *above* the controller:

```sh
echo clear > /dev/mpc; ./cpuload -n 8 -p 70 -t 10; cat /dev/mpc
```

Nearly every period is missed: the controller does not run at all for 10
seconds. `/dev/mpc` reports how many of the misses are periods that were
skipped entirely. When the load ends the controller resumes on the next
period. The simulated plant only advances when the controller sends it a
force, so the pole is frozen while the controller is starved; if it was
mid-swing it resumes from there. Either way, `echo reset > /dev/mpc`
re-initializes the solver and swings the pole up again without restarting
the controller (tested 3 times on the emulated aarch64 VM: upright 2–3 s
after the reset, 0 solver errors). Use as many threads as there are CPUs: with one CPU left free
(tested: `-n 3` on a 4-CPU target) the controller still runs on time. That is the experiment
that shows why priority assignment, not raw speed, decides whether a
control loop is real-time.

## 10. Interpret the numbers honestly

On a QEMU virtual machine without hardware acceleration (for example on an
Apple Silicon Mac), every instruction is translated by the emulator, and
the emulator's own threads compete with everything on the host. Expect
correct results with solve times around 2 ms and occasional spikes of
15–25 ms that cause a few deadline misses. Those spikes are the host, not
QNX. Use `ALLOW_MISSES=1 ./run-on-target.sh` there.

With KVM (x86_64, `-cpu host`) the median solve is about 0.1 ms with the
AVX2 kernels and 0.12 ms with `GENERIC`, the worst response is about 1.5 ms
without load and 3.1 ms under load, and the controller has most of each
20 ms period to spare. Under WSL2 the wake-up latency is around 0.4 ms
because of the nested virtualization timer path; expect less on bare
hardware.
The comparison between `ARMV8A_ARM_CORTEX_A57` and `GENERIC` builds is
meaningful only on hardware.

## 11. Change the controller

The MPC problem is defined in Python in
[`demo/gen/generate.py`](../demo/gen/generate.py) and exported as C code
with acados' code generator. Python runs only on the development host. To
try a different horizon, cost or force limit:

```sh
pip install -e third_party/acados/interfaces/acados_template
export ACADOS_SOURCE_DIR=$PWD/third_party/acados   # needs a host build of acados
python demo/gen/generate.py
./build.sh aarch64
```

If you change the number of shooting intervals or the horizon, keep
`MPC_TF` in [`demo/src/mpc.h`](../demo/src/mpc.h) in step: the control
period is `MPC_TF / N`.

## Where to go next

- Replace the simulated plant with a real one: keep the `cartpole` message
  protocol in [`demo/src/proto.h`](../demo/src/proto.h) and implement it in a
  driver process that talks to your motor controller.
- Run the plant and the controller on different QNX nodes: register the
  name with `NAME_FLAG_ATTACH_GLOBAL` and run the global name service, and
  the same `MsgSend` crosses the network over Qnet.
- Use the same build for other acados problems: everything in `build.sh`
  except the demo is generic.
