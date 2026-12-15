"""Scan a replylog3 raw file for replies that pass the CRC but carry values
the board was not in: GET_STATE with mode != 2, brakes != EXPECT_BRAKES, an
e-stop, or a speed setpoint other than the ones commanded; GET_WATCHDOG
replies other than the armed, untripped one. Read-only.

  python passscan.py RAWFILE EXPECT_BRAKES SP1 SP2
"""

import collections
import sys

from crumbs_i2c._frame import crc8

path, brakes_ok, sp1_ok, sp2_ok = sys.argv[1], int(sys.argv[2], 0), int(sys.argv[3]), int(sys.argv[4])
counts = collections.Counter()
for line in open(path):
    t, hexs = line.split()
    raw = bytes.fromhex(hexs)
    if len(raw) < 4:
        counts["short"] += 1
        continue
    n = 3 + raw[2] + 1
    if raw[2] > 27 or n > len(raw):
        counts["bad length"] += 1
        continue
    frame = raw[:n]
    if crc8(frame[:-1]) != frame[-1]:
        counts["crc fail"] += 1
        continue
    counts["crc pass"] += 1
    op, data = frame[1], frame[3:-1]
    if op == 0x80 and len(data) == 20:
        mode, sp1, sp2 = data[0], int.from_bytes(data[5:7], "little", signed=True), int.from_bytes(data[7:9], "little", signed=True)
        brakes, estop = data[17], data[18]
        if mode != 2 or brakes != brakes_ok or estop != 0 or sp1 != sp1_ok or sp2 != sp2_ok:
            counts["state passed CRC but wrong"] += 1
            print(t, "STATE", frame.hex(), f"mode={mode} sp={sp1},{sp2} brakes={brakes:#x} estop={estop}")
    elif op == 0x7D:
        if data.hex() != "01e8030002":
            counts["wdog passed CRC but wrong"] += 1
            print(t, "WDOG", frame.hex())
    else:
        counts[f"other opcode {op:#x} passed CRC"] += 1
        print(t, "OTHER", frame.hex())
print(dict(counts))
