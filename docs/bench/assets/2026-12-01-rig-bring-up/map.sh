#!/bin/bash
# Drive one motor open loop at a PWM for some seconds, logging GET_STATE;
# brakes both motors and returns to [OPEN][OPEN] on exit.
# usage: map.sh ADDR MOTOR PWM SECONDS LOG
cd ~/dcmt-test-m4 || exit 1
export DCMT_ADDR=$1
M=$2; P=$3; T=$4; LOG=$5
B="venv5/bin/python dcmt_bench5.py"
stop() { $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; echo DONE; }
trap stop EXIT
$B mode 0 0
$B state
if [ "$M" = 1 ]; then $B brake 0 1 && $B open "$P" 0; else $B brake 1 0 && $B open 0 "$P"; fi
$B speedlog "$M" "$T" > "$LOG" 2>&1
grep -E "summary|peak 1 s|failed" "$LOG"
$B state
