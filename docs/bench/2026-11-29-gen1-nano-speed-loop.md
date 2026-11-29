---
title: "2026-11-29: the speed loop on a gen1 classic Nano"
parent: Bench Records
---

# 2026-11-29: the speed loop on a gen1 classic Nano

**Status: pass to 300 RPM, with three findings.** On a gen1 DCMT with a classic Nano (ATmega328P) and the 36PG motor on motor 1, the speed loop holds its target up to 300 RPM:

- the encoder runs the right way through `DCMT_PORT1_ENCODER_INVERT` (#124), with no wiring changed;
- each run from 100 to 300 RPM reached the target within 0.24 s and averaged within 0.3 % of it over the last 5 s, including at 300 RPM with a second host polling the bus at 10 Hz;
- a light grip and its release recover with 10 % overshoot, and a full stop latches `M1_STALL` and brakes.

The findings:

- **Counts are lost above about 300 RPM in speed mode.** At 400 and 450 RPM the loop held PWM at feedforward plus the trim bound, which the open-loop sweep puts at about 439 and 489 RPM, but measured only 317 and 302. The same build counts correctly to 482 RPM in open loop.
- **`DCMT_SERVO_MAX_PWM` caps the speed loop.** At its default of 150 the drive stops at PWM 150, about 280 RPM on this motor, on every MCU.
- **Cut-short replies on the bus.** 0.82 % of `GET_STATE` replies at 300 RPM came back cut short, the rest of the frame reading 0xFF. None passed the CRC with wrong values.

**Verifies:** #124 on hardware (PR #125), and the classic Nano's speed loop for a 100–300 RPM rig.
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware A | `248aeb5` (feat/encoder-invert-124, #125), env `gen1_nano` with `-DDCMT_ENABLE_SPEED_LOOP=1 -DDCMT_PORT1_ENCODER_INVERT=1`. 29648 B flash (96.5 %), 1236 B RAM, hex md5 `1f923c77…`. CRUMBS 0.17.0, bread-crumbs-contracts 0.13.0, LMD18200 0.1.5, DCMotorServo 2.0.1, bread-slice-core 0.2.0, Encoder 1.4.4, PID 1.2.1 |
| Firmware B | Firmware A with `-DDCMT_SERVO_MAX_PWM=255`. 29648 B flash, hex md5 `63803695…`. Steps S3 onwards |
| Flashing | over the Nano's USB from a workstation, avrdude `-p m328p -c arduino -b 115200`, written and verified. The board stayed on the backplane, with the motor supply on |
| Board | gen1 DCMT on a classic Nano, I2C address 21 |
| Motors | motor 1: the 36PG bench motor, 848 counts per output turn, on the upper header J3 (silked "ENC 2"; firmware motor 1 on G1, `docs/hardware-revisions.md`), shaft free. Motor 2: none, braked |
| Speed settings | Kp 0.6, Ki 3.0 (the defaults), trim 20, feedforward from step F3, resent after each flash |
| Controller | Raspberry Pi 4, I2C at 50 kHz, CRUMBS Python binding 0.16.2, through [`dcmt_bench.py`](assets/2026-11-07-speed-ff-and-position/dcmt_bench.py) (md5 `61a4726a…`, the 11-07 copy) and [`replylog3.py`](assets/2026-11-29-gen1-nano-speed-loop/replylog3.py) (md5 `7a282fea…`): `GET_STATE` every 100 ms with retries off, logging every raw read |
| Lease | not armed. Each motion step ran in one shell with an exit trap that set the setpoints to 0, braked both motors and returned to open loop |

## Steps and Results

Times are the controller's clock.

### Feedforward

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| F1 firmware A: `version`, `caps`, `state`, `faults` | module major 3, caps bit 13 | `major=3, minor=0, patch=0`; caps `0103ff2f0000` (flags `0x2FFF`, bit 13 set; main's build without the speed loop reported `0x0FF7`); mode 0, position 0, no faults | pass |
| F2 `ffsweep 1 30 60 90 120 150 200 250` | +PWM gives +RPM; linear above a small static | +38.5/−44.1 at 30 up to +460.1/−481.8 at 250. Forward 1.9175 RPM/PWM, static 9.2; reverse 2.0014, static 7.8. 0 bad replies | pass |
| F3 `raw 0x06 07d2071400000014`: M1 static 7, 2.002 RPM/PWM, trim 20; M2 zeros | ack OK | status 1 | pass |
| F4 `raw 0x06 07d20714` (4 bytes) | refused | status 2, reason 1 | pass |

F2 is the check on #124. Main's `gen1_nano` build on the same wiring read +PWM as negative RPM, and its sweep (+456.1/−478.9 at 250) matches this one to within 1 %. So the speed-loop build, idle in open loop, still counts the motor's top speed. F3 takes the lower static and the higher RPM per PWM of the two directions, which is the lower drive.

| PWM | Forward RPM | Reverse RPM |
| --- | --- | --- |
| 30 | +38.5 | −44.1 |
| 60 | +98.0 | −103.8 |
| 90 | +155.0 | −164.0 |
| 120 | +212.7 | −224.2 |
| 150 | +271.0 | −286.6 |
| 200 | +367.1 | −387.7 |
| 250 | +460.1 | −481.8 |

### Speed

Closed loop (mode 2), motor 2 braked, polled every 100 ms. "Last 5 s" is the mean of the position-derived RPM over the run's last 5 s. Runs alternate direction to keep the 16-bit position off its clamp. "PWM held" is the range of applied PWM after the first second.

| Step | Target RPM | Within 5 % (200 ms RPM) | Last 5 s | PWM held | Failed polls | Result |
| --- | --- | --- | --- | --- | --- | --- |
| S1 firmware A, 12 s | +100 | 0.22 s | 100.0 | 58–61 | 0 of 120 | pass |
| S2 firmware A, 9 s | −300 | never | −282.2 | −150 throughout | 0 of 90 | **fail** (finding: the PWM cap) |
| S3 firmware B, 7 s | +300 | 0.22 s | 299.6 | 160–175 | 0 of 70 | pass |
| S4 firmware B, 7 s | +350 | 0.22 s | 343.7 | 189–202 | 0 of 70 | **finding**: the loop reads 1.8 % low, but the PWM held puts the true speed at about 360, 3 % over (counts lost) |
| S5 firmware B, 9 s | −400 | never | −317.2 | −227 throughout | 0 of 90 | **fail** (finding: counts lost) |
| S6 firmware B, 9 s | −450 | never | −302.1 | −252 throughout | 0 of 90 | **fail** (finding: counts lost) |
| L1 firmware B, 10 s, with `replylog3.py 21 14` polling alongside | +300 | 0.24 s | 299.2 | 158–175 | 0 of 100 | pass |

No step latched a fault. In L1 the second poller logged `polls=104 failed=1 max_gap_ms=141`; its one failure is a cut-short reply (Bus). Its `GET_WATCHDOG` reads failed with `ReplyMismatch`, because two hosts were staging `SET_REPLY` at once.

What the sweep fit predicts for the PWM each run held, against what the loop measured:

| Target | PWM held | Sweep fit at that PWM | Measured | Short by |
| --- | --- | --- | --- | --- |
| +300 | 160–175 | about 304 | 299.6 | about 1–2 % |
| +350 | 189–202 | about 360 | 343.7 | about 5 % |
| −400 | −227 | about −439 | −317.2 | about 28 % |
| −450 | −252 | about −489 | −302.1 | about 38 % |

### Bus

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| B1 firmware B: M1 at +300 RPM in speed mode for 180 s, `replylog3.py 21 180` the only poller | no lockup, no fault | No lockup, no fault, no lease trip. `polls=1336 failed=11 max_gap_ms=135`: 0.82 %, every one a reply cut short and padded with 0xFF, ending between byte 3 and byte 17. One `GET_WATCHDOG` read also failed CRC. `passscan.py` found no `GET_STATE` reply that passed the CRC with wrong values | pass, with the cut-short finding |

### Grip

Firmware B, M1 at −100 RPM in speed mode for 30 s. The position was pinned at its clamp from B1, so these read the firmware's own speed (`spd`), not position.

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| G1 hard grip at about 15.8 s | PWM rises to feedforward plus trim; a held shaft latches a stall | The speed fell to 0 by 15.92 s and PWM went from −58 to −77, the feedforward of 57 plus the trim bound of 20. At 18.02 s **`M1_STALL` latched**, both brakes engaged and PWM went to 0. The following `SET_SETPOINT` and `SET_MODE` were refused, reason 8, until `CLEAR_FAULTS` | pass |
| G2 light grip, about 9.6–14.1 s | the shaft slows; PWM rises no further than feedforward plus trim; recovers on release; no stall latch | The speed fell to between −53 and −77 RPM with PWM at −77. On release it peaked at −110 (10 % over) at 14.42 s, was back within 4 % by 14.93 s and stayed at −96 to −101 to 30 s. 0 of 300 polls failed, no fault | pass |

## Raw Output

All in [`assets/2026-11-29-gen1-nano-speed-loop/`](assets/2026-11-29-gen1-nano-speed-loop/):

- [`ffsweep-m1.txt`](assets/2026-11-29-gen1-nano-speed-loop/ffsweep-m1.txt): F2.
- S1–S6: [`speed-100.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-100.txt), [`speed-n300-cap150.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-n300-cap150.txt), [`speed-300.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-300.txt), [`speed-350.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-350.txt), [`speed-n400.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-n400.txt), [`speed-n450.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-n450.txt).
- [`speed-300-poll10.txt`](assets/2026-11-29-gen1-nano-speed-loop/speed-300-poll10.txt) and [`poll10-300-replylog.txt`](assets/2026-11-29-gen1-nano-speed-loop/poll10-300-replylog.txt): L1.
- [`bus-300.txt`](assets/2026-11-29-gen1-nano-speed-loop/bus-300.txt) and [`bus-300-raw.txt`](assets/2026-11-29-gen1-nano-speed-loop/bus-300-raw.txt): B1, every raw read.
- [`grip-hard-m1.txt`](assets/2026-11-29-gen1-nano-speed-loop/grip-hard-m1.txt) and [`grip-light-m1.txt`](assets/2026-11-29-gen1-nano-speed-loop/grip-light-m1.txt): G1 and G2.

F1, F3, F4 and the `passscan.py` count were read from the commands' own output, which isn't kept as a file. They are quoted in the tables.

## Not Checked

- The loop pass time on the classic Nano, and the speed against an independent tachometer. The count loss in S4–S6 is inferred from the PWM held and the open-loop fit.
- Position mode, and anything on motor 2.
- The lease: it was not armed for any step.
- A grip at another speed, and reverse entry (#62) on this MCU.
- `DCMT_PORT2_ENCODER_INVERT` on hardware. The host tests cover both ports.
- The gen1 board with a Nano Every (`gen1_nanoevery`), the fallback if a rig needs more than 300 RPM.

## Notes

- **Counts lost in speed mode (S4–S6).** On the ATmega328P the encoder pins (A2/A3 for motor 1) have no interrupts, so the Encoder library reads them on each `read()`, once per loop pass, and resolves one missed step between reads. In open loop the same build counted the motor to 482 RPM, about 6800 steps per second. In speed mode, where the loop does more work each pass, the measured speed fell short of the sweep fit by about 5 % at 350 RPM and 28 % at 400. At 350 the loop still read near its target, so the shaft ran about 3 % fast. 350 is the first speed where the loss shows. The loop then pushes PWM to feedforward plus the trim bound and stays there. The rig this board is for runs at 100–300 RPM, where the shortfall is within the fit's spread (S3, L1).
- **The PWM cap (S2).** `DCMT_SERVO_MAX_PWM` (`config_hardware.h`, default 150) is applied to both servos at setup and bounds the speed loop's drive as well as the position loop's. At 150 this motor tops out near 280 RPM; firmware B raises it to 255. 500 RPM is beyond this motor at any PWM: 250 gives about 460–480.
- **Cut-short replies (B1).** Every failed read in B1 is a frame that stops partway and reads 0xFF to the end, at a varying length. That is the classic Nano's signature (feastorg/Slice_RLHT#81, feastorg/CRUMBS#130). The Nano Every in #119 showed flipped bits instead. A retry recovers the failed reads, but about 1 in 256 cut-short replies passes the CRC-8 (feastorg/CRUMBS#130). At 0.82 % of 10 polls a second, that is roughly one accepted bad reply every 52 minutes (estimate: 0.0082 × 10 / 256 ≈ 3.2 × 10⁻⁴ per second). B1 saw 0 of 11 pass, which is consistent with that rate.
- **The stall latch time (G1).** The shaft stopped at 15.92 s and the stall latched at 18.02 s, though `DCMT_STALL_TIMEOUT_MS` is 1000. A 4-count slip at 16.92 s, which reaches `DCMT_STALL_MIN_COUNTS`, probably restarted the window: 16.92 s plus 1 s is where it latched.
- **Two hosts on one bus (L1).** `replylog3.py` and `speedlog` each stage `SET_REPLY` before reading. When the two interleave, one reads the other's reply, which is where L1's `ReplyMismatch` lines come from. Both polled `GET_STATE`, so the state reads stayed valid.
