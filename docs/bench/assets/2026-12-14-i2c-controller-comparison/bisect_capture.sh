#!/bin/sh
# #119 bisect: one 180 s capture of the flashed variant NAME, with M1
# commanded to 120 RPM in speed mode, M2 braked, the lease armed.
# Writes bisect-NAME.txt (events) and bisect-NAME-raw.txt (every read),
# then scans the raw file for corrupt replies that passed the CRC.
set -u
NAME=$1
cd "$HOME/dcmt-bench" || exit 1
B="venv/bin/python -u dcmt_bench.py"
$B version | tail -1
$B clear | tail -1
$B fclear | tail -1
$B wdl 1000 0 | tail -1
$B mode 2 | tail -1
$B sp5 2 120 0 | tail -1
$B brake 0 1 | tail -1
venv/bin/python -u replylog3.py 21 180 "bisect-$NAME-raw.txt" > "bisect-$NAME.txt" 2>&1
$B brake 1 1 | tail -1
$B sp5 2 0 0 | tail -1
$B wd 0 | tail -1
$B wdog | tail -1
$B faults | tail -1
echo "== $NAME events"
grep -v " fail \|wdog read failed" "bisect-$NAME.txt"
echo "== $NAME pass scan"
venv/bin/python -I passscan.py "bisect-$NAME-raw.txt" 0x02 120 0 | tail -5
