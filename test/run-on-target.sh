#!/bin/sh
# Run on the QNX target, from the directory holding the binaries:
#   ./run-on-target.sh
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
./mpc_controller -q -t 10 -k 5 || fail=1
kill $plant 2>/dev/null

echo
if [ $fail -eq 0 ]; then echo "ALL TESTS PASSED"; else echo "SOME TESTS FAILED"; fi
exit $fail
