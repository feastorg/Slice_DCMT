#!/bin/bash
# dcmt1: run the sampler (motor 1) at PWM 153 (60 %) for 30 s while logging GET_INPUTS.
# Brakes both motors and returns to [OPEN][OPEN] on exit.
cd ~/dcmt-test-m4 || exit 1
export DCMT_ADDR=21
B="venv5/bin/python dcmt_bench5.py"
stop() { $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; echo DONE; }
trap stop EXIT
$B inputs 4 > d1-turb-rest-m5.log 2>&1
$B mode 0 0
$B brake 0 1 && $B open 153 0 || exit 1
$B inputs 60 > d1-turb-60pct-m5.log 2>&1
grep -oE "p1b=[0-9]+" d1-turb-60pct-m5.log | cut -d= -f2 | sort -n | awk '{a[NR]=$1} END {print "p1b counts: n=" NR " min=" a[1] " median=" a[int((NR+1)/2)] " max=" a[NR]}'
grep -oE "p1b=[0-9]+" d1-turb-rest-m5.log | tail -1 | sed 's/^/rest before run: /'
