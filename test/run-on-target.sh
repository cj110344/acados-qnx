#!/bin/sh
# Run on the QNX target, from the directory holding the binaries:
#   ./run-on-target.sh
#   ALLOW_MISSES=1 ./run-on-target.sh   # deadline misses warn instead of fail
# 1. BLASFEO optimized kernels vs reference, 2. closed-loop MPC functional
# check + solve times, 3. 10 s real-time run (plant + controller processes).
fail=0
cd "$(dirname "$0")" || exit 1

echo "== 1. BLASFEO kernel check"
./blasfeo_check || fail=1

echo
echo "== 2. MPC closed-loop swing-up (no timer), 4 x 250 solves"
./mpc_bench -n 250 -r 4 || fail=1

echo
echo "== 3. real-time loop: cartpole_plant + mpc_controller, 10 s, kick at 5 s"
./cartpole_plant -q &
plant=$!
sleep 1
./mpc_controller -q -t 10 -k 5
rc=$?
kill $plant 2>/dev/null
# mpc_controller exits with 3 when the only problem was deadline misses.
# ALLOW_MISSES=1 (for emulators such as QEMU TCG, whose timing is not
# representative) reports them as a warning instead of a failure.
if [ $rc -eq 3 ] && [ "${ALLOW_MISSES:-0}" = 1 ]; then
    echo "WARNING: deadline misses ignored (ALLOW_MISSES=1, e.g. emulated target)"
    warn=1
elif [ $rc -ne 0 ]; then
    fail=1
fi

echo
if [ $fail -ne 0 ]; then
    echo "SOME TESTS FAILED"
elif [ "${warn:-0}" = 1 ]; then
    echo "ALL TESTS PASSED (with warnings: real-time deadline misses allowed)"
else
    echo "ALL TESTS PASSED"
fi
exit $fail
