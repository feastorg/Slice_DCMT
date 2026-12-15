"""Exact failure kinds for GET_WATCHDOG reads in a replylog3 raw file (#145).

The board's watchdog reply is fixed for the whole capture (EXPECT, default
027d0501e8030000d7: armed, 1000 ms, not tripped, 0 trips), so every failed
GET_WATCHDOG read can be compared with it byte for byte. A read is taken to
be a GET_WATCHDOG read if it is not a GET_STATE frame (byte 1 is not 0x80 or
0x00 with byte 2 0x14 or 0x94) and differs from EXPECT in at most 4 bytes.
Read-only.

  python wdogdiff.py RAWFILE [EXPECT]
"""

import collections
import sys

path = sys.argv[1]
expect = bytes.fromhex(sys.argv[2] if len(sys.argv) > 2 else "027d0501e8030000d7")
n = len(expect)
kinds = collections.Counter()
diff_kinds = collections.Counter()
pos = collections.Counter()
total = 0
for line in open(path):
    t, hexs = line.split()
    raw = bytes.fromhex(hexs)
    if len(raw) > 2 and raw[1] in (0x80, 0x00) and raw[2] in (0x14, 0x94):
        continue  # a GET_STATE read
    head = raw[:n]
    d = [i for i in range(n) if head[i] != expect[i]]
    if len(d) > 4:
        # cut short? the read becomes 0xFF from some byte on
        cut = next((i for i in range(n) if all(x == 0xFF for x in head[i:])), None)
        if cut is not None and all(head[i] == expect[i] for i in range(cut)):
            total += 1
            kinds[f"0xFF from byte {cut}"] += 1
        continue
    total += 1
    if not d:
        kinds["intact"] += 1
        continue
    flips = [i for i in d if head[i] ^ expect[i] == 0x80]
    ffs = [i for i in d if head[i] == 0xFF and i not in flips]
    rest = [i for i in d if i not in flips and i not in ffs]
    for i in d:
        pos[i] += 1
    if rest:
        kinds["other change"] += 1
    elif ffs and not flips:
        kinds["0xFF bytes"] += 1
    elif ffs:
        kinds["top bit + 0xFF"] += 1
    else:
        kinds[f"top bit toggled in {len(flips)} byte(s)"] += 1
    for i in flips:
        diff_kinds["set" if head[i] & 0x80 else "cleared"] += 1
print("GET_WATCHDOG reads", total)
for k, v in sorted(kinds.items()):
    print("  ", k, v)
print("toggled top bits: set", diff_kinds["set"], "cleared", diff_kinds["cleared"])
print("changed byte positions", dict(sorted(pos.items())))
