#!/bin/bash
# Per-motor modes, steps 2-6, on the one-encoder speed build. Runs detached;
# brakes both motors and returns to [OPEN][OPEN] on exit.
cd ~/dcmt-bench || exit 1
B="venv-m5/bin/python dcmt_bench5.py"
stop() { $B wd 0; $B sp5 2 0 0; $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; $B wdog; echo DONE; }
trap stop EXIT

echo "== step 2: motor 1 SPEED 300, motor 2 OPEN at PWM 60"
$B raw 0x06 07d2071400000014
$B mode 2 0
$B sp5 2 300 0
$B brake 0 0
$B open 0 60
$B state
$B speedlog 1 8 300 > m5-step2.log 2>&1
grep -E "summary|mean over|within 5" m5-step2.log
awk '$2 ~ /^[0-9]+\.[0-9]+$/ && $2+0 >= 1.0 {print $7}' m5-step2.log | sort -n | sed -n '1p;$p' | tr '\n' ' '; echo "(motor 1 PWM range)"
$B state

echo "== step 3: SET_OPEN_LOOP(50,60) while motor 1 is in SPEED"
$B open 50 60
$B state

echo "== step 4: [SPEED][SPEED] and [POS][POS]"
$B mode 2 2
$B state
$B mode 1 1
$B state

echo "== step 5: lease trip during speed"
$B wdl 1000 0
sleep 1.6
$B wdog
$B state
$B sps
$B clear
$B wd 0
$B state

echo "== step 6: back to speed, then [OPEN][OPEN] in one frame"
$B sp5 2 300 0
$B brake 0 1
$B watch 3
$B state
$B mode 0 0
$B state
sleep 1
$B state
