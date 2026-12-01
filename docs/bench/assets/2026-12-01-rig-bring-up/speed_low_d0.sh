#!/bin/bash
# dcmt0: impeller (motor 1) in closed-loop speed at low targets, pump (motor 2) open loop, braked.
# Brakes both motors and returns to [OPEN][OPEN] on exit.
cd ~/dcmt-test-m4 || exit 1
export DCMT_ADDR=20 MOTOR_CPR=848
B="venv5/bin/python dcmt_bench5.py"
stop() { $B sp5 2 0 0; $B open 0 0; $B brake 1 1; $B mode 0 0; $B state; $B faults; echo DONE; }
trap stop EXIT
$B raw 0x06 00d6051400000014 || exit 1
$B mode 2 0 || exit 1
$B brake 0 1 || exit 1
for T in 30 50 70; do
    $B sp5 2 "$T" 0 > /dev/null
    $B speedlog 1 10 "$T" > "d0-speed-$T.log" 2>&1
    mean=$(grep -oE "mean over the last 5 s: -?[0-9.]+" "d0-speed-$T.log" | grep -oE -- "-?[0-9.]+$")
    w5=$(grep -oE "first within 5 % of [0-9]+ \(200 ms RPM\): [^ ]+" "d0-speed-$T.log" | grep -oE "[^ ]+$")
    pw=$(awk '$2 ~ /^[0-9]+\.[0-9]+$/ && $2+0 >= 1.0 {print $7}' "d0-speed-$T.log" | sort -n | sed -n '1p;$p' | tr '\n' ' ')
    fails=$(grep -oE "[0-9]+ failed" "d0-speed-$T.log")
    echo "T=$T mean=$mean within5%=$w5 pwm=[$pw] $fails"
done
$B state
