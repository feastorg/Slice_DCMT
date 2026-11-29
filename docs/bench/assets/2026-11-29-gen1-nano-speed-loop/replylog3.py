"""replylog.py plus the board's state: poll GET_STATE at one DCMT every 100 ms
for SECONDS with the binding's retries off, and print
  - every reply that fails, with its raw bytes;
  - every change in mode, the two applied PWMs' signs, or the brakes;
  - GET_WATCHDOG every poll, when it changes;
and append every raw read (GET_STATE and GET_WATCHDOG) to RAWFILE.
  - any gap between the starts of two polls over 300 ms.
Its polls are reply builds, which refresh a lease armed with flags 0.
Read-only.

  python replylog3.py ADDR SECONDS RAWFILE
"""

import sys
import time

from bread_crumbs_contracts import dcmt_ops as d
from crumbs_i2c import Controller, LinuxBus


def stamp():
    return time.strftime("%H:%M:%S") + f".{int(time.time() * 1000) % 1000:03d}"


def sign(v):
    return (v > 0) - (v < 0)


def main():
    addr, seconds = int(sys.argv[1], 0), float(sys.argv[2])
    rawfile = open(sys.argv[3], "w")
    polls = bad = 0
    max_gap = 0.0
    with LinuxBus("/dev/i2c-1") as bus:
        last = {}
        real_read = bus.read

        def read(address, count):
            last["raw"] = real_read(address, count)
            rawfile.write(f"{stamp()} {last['raw'].hex()}\n")
            return last["raw"]

        bus.read = read
        c = Controller(bus, query_attempts=1)
        print(stamp(), f"start addr={addr}", flush=True)
        prev_state = prev_wd = None
        prev_t = None
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            t = time.monotonic()
            if prev_t is not None:
                gap = t - prev_t
                max_gap = max(max_gap, gap)
                if gap > 0.3:
                    print(stamp(), f"gap {gap * 1000:.0f} ms since the last poll", flush=True)
            prev_t = t
            polls += 1
            last.clear()
            try:
                q = c.query(addr, type_id=d.DCMT_TYPE_ID, opcode=d.DCMT_OP_GET_STATE)
                s = d.dcmt_parse_state_payload(q.data)
                key = (s.mode, sign(s.m1_pwm), sign(s.m2_pwm), s.brakes)
                if key != prev_state:
                    print(stamp(), f"state mode={s.mode} m1_pwm={s.m1_pwm} m2_pwm={s.m2_pwm} "
                          f"brakes=0b{s.brakes:02b}", flush=True)
                    prev_state = key
            except Exception as e:
                bad += 1
                print(stamp(), "fail", repr(e), last.get("raw", b"").hex(), flush=True)
            if True:
                try:
                    w = c.query(addr, type_id=d.DCMT_TYPE_ID, opcode=0x7D).data.hex()
                    if w != prev_wd:
                        print(stamp(), f"wdog {w}", flush=True)
                        prev_wd = w
                except Exception as e:
                    print(stamp(), "wdog read failed", repr(e), flush=True)
            time.sleep(0.1)
    rawfile.close()
    print(f"polls={polls} failed={bad} max_gap_ms={max_gap * 1000:.0f}", flush=True)


if __name__ == "__main__":
    main()
