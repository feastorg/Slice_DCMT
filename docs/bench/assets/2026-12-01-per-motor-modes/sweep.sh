#!/bin/bash
# Per-motor modes, step 1: motor 1 in SPEED, motor 2 OPEN; sweep motor 1.
# Runs detached on the Pi; brakes both motors and returns to [OPEN][OPEN] on exit.
cd ~/dcmt-bench || exit 1
B="venv-m5/bin/python dcmt_bench5.py"
stop() { $B sp5 2 0 0; $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; echo DONE; }
trap stop EXIT
$B raw 0x06 07d2071400000014 || exit 1
$B mode 2 0 || exit 1
$B state
$B brake 0 1 || exit 1
for T in 100 200 300 350 400 450; do
    $B sp5 2 "$T" 0 > /dev/null
    $B speedlog 1 6 "$T" > "m5-sweep-$T.log" 2>&1
    mean=$(grep -oE "mean over the last 5 s: -?[0-9.]+" "m5-sweep-$T.log" | grep -oE -- "-?[0-9.]+$")
    pw=$(awk '$2 ~ /^[0-9]+\.[0-9]+$/ && $2+0 >= 1.0 {print $7}' "m5-sweep-$T.log" | sort -n | sed -n '1p;$p' | tr '\n' ' ')
    fails=$(grep -oE "[0-9]+ failed" "m5-sweep-$T.log")
    echo "T=$T mean=$mean pwm=[$pw] $fails"
done
