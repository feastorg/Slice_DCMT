#!/bin/bash
# dcmt0 impeller open-loop sweep for its feedforward fit (848 counts/turn).
# Brakes both motors and returns to [OPEN][OPEN] on exit.
cd ~/dcmt-test-m4 || exit 1
export DCMT_ADDR=20 MOTOR_CPR=848
B="venv5/bin/python dcmt_bench5.py"
stop() { $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; echo DONE; }
trap stop EXIT
$B mode 0 0
$B ffsweep 1 30 60 90 120 150 > d0-ffsweep.log 2>&1
grep -E "ffsweep (motor|forward|reverse|suggest)|bad replies" d0-ffsweep.log
