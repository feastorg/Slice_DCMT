"""Classify every failed read in a replylog3 raw file (#145). Read-only.

A read fails if its length byte is impossible or its CRC does not match.
Each failure is put in the first kind that explains it:
  bit7 xK   toggling the top bit of K bytes (K = 1, 2 or 3, the length and
            opcode bytes included) gives a frame whose CRC passes
  ff-tail   the reply turns into 0xFF before its declared end (cut short)
  other     none of the above
Failures are grouped by the opcode the read should carry: 0x80 GET_STATE or
0x7D GET_WATCHDOG, after undoing the toggles where those explain it.
Also counts CRC-passing replies whose values are not what the board was set
to: watchdog bytes other than EXPECT_WDOG, GET_STATE mode other than 2.

  python failkind.py RAWFILE [EXPECT_WDOG]
"""

import collections
import itertools
import sys

from crumbs_i2c._frame import crc8

path = sys.argv[1]
expect_wdog = sys.argv[2] if len(sys.argv) > 2 else "01e8030000"


def parse(buf):
    """Return the frame if buf starts with a CRC-passing frame, else None."""
    if len(buf) < 4:
        return None
    ln = buf[2]
    n = 3 + ln + 1
    if ln > 27 or n > len(buf):
        return None
    return buf[:n] if crc8(bytes(buf[: n - 1])) == buf[n - 1] else None


def explain(raw):
    span = min(len(raw), 24)
    for k in (1, 2, 3):
        for pos in itertools.combinations(range(span), k):
            b = bytearray(raw)
            for p in pos:
                b[p] ^= 0x80
            f = parse(b)
            if f is not None:
                return f"bit7 x{k}", f, pos
    return None, None, None


reads = collections.Counter()
kinds = collections.Counter()
bit7_pos = collections.Counter()
wrong = collections.Counter()
for line in open(path):
    t, hexs = line.split()
    raw = bytearray(bytes.fromhex(hexs))
    f = parse(raw)
    if f is not None:
        op = f[1]
        name = {0x80: "state", 0x7D: "wdog"}.get(op, f"op{op:#x}")
        reads[name] += 1
        data = f[3:-1]
        if op == 0x7D and data.hex() != expect_wdog:
            wrong["wdog"] += 1
        if op == 0x80 and data[0] != 2:
            wrong["state mode"] += 1
        continue
    kind, fixed, pos = explain(raw)
    if fixed is not None:
        name = {0x80: "state", 0x7D: "wdog"}.get(fixed[1], f"op{fixed[1]:#x}")
        for p in pos:
            bit7_pos[p] += 1
    else:
        name = {0x80: "state", 0x7D: "wdog"}.get(raw[1] if len(raw) > 1 else None, "unknown")
        ln = raw[2] if len(raw) > 2 else 0
        end = 3 + ln + 1
        if any(all(x == 0xFF for x in raw[i:end]) for i in range(3, min(end, len(raw)))):
            kind = "ff-tail"
        else:
            kind = "other"
    reads[name] += 1
    kinds[(name, kind)] += 1

print("reads", dict(reads))
fails = collections.Counter()
for (name, kind), c in kinds.items():
    fails[name] += c
print("failed", dict(fails))
for k in sorted(kinds):
    print("  ", k[0], k[1], kinds[k])
print("toggled byte positions", dict(sorted(bit7_pos.items())))
print("passed CRC but wrong", dict(wrong))
