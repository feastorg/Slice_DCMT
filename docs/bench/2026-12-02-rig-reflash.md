---
title: "2026-12-02: rig reflash with bread-slice-core 0.2.1"
parent: Bench Records
---

# 2026-12-02: rig reflash with bread-slice-core 0.2.1

**Status: pass.** Both DCMT boards on the bioreactor rig run `main` at `09c9779`, which pins bread-slice-core 0.2.1 (#138), with the same build settings as the [2026-12-01 rig bring-up](2026-12-01-rig-bring-up.md). Each answers with module major 5, its caps and no faults. dcmt0's motor 1 still turns the impeller, at the same speed for the same PWM as on 12-01.

**Verifies:** the run-1 builds of #138 on the rig's boards. The watchdog fix itself (feastorg/bread-slice-core#6) is not exercised here (Not Checked).
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware | Slice_DCMT `09c9779`, bread-slice-core 0.2.1 (read from each env's `.pio/libdeps/<env>/bread-slice-core/library.json` before flashing), bread-crumbs-contracts 0.15.0, CRUMBS 0.17.0. dcmt0: env `gen1_nano_m1enc_speed` with `PLATFORMIO_BUILD_FLAGS="-DI2C_ADR=20"`, `MOTOR1_CPR` the default 848, 30450 B, hex md5 `282697bb…`. dcmt1: env `gen1_nano_analog1`, address 21, 18124 B, hex md5 `b291cc75…`. Both built with no warnings |
| Flashing | over each Nano's USB from a workstation while the board sat on the rig's backplane, one board at a time, avrdude `-p m328p -c arduino -b 115200`, written and verified. USB unplugged afterwards |
| Boards | as on 12-01: dcmt0 (impeller on motor 1 with its encoder on port 1, pump on motor 2) and dcmt1 (sampler on motor 1, second pump on motor 2, turbidity on port 1 terminal B) |
| Controller | the rig's Raspberry Pi, I2C at 50 kHz, crumbs-i2c 0.16.2 and bread-crumbs-contracts 0.15.0, through the 12-01 [`dcmt_bench5.py`](assets/2026-12-01-per-motor-modes/dcmt_bench5.py) and [`map.sh`](assets/2026-12-02-rig-reflash/map.sh). The rig's runtime was stopped throughout |
| Observer | Cam at the rig |

## Steps and Results

Times are the controller's clock.

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| B `wdog` on each board before its flash | a reading to compare against | both `0188130101`: armed, 5000 ms, tripped once. The runtime's stop, minutes before, ended their feeds | — |
| F1 flash dcmt0; `version`, `caps`, `state`, `faults`, `wdog` | major 5; the 12-01 caps; the board resets | `major=5`; caps `0103ffad0000`; `mode=0,0`, no faults; `wdog 0000000000`. The cleared watchdog shows the flashed Nano is dcmt0 | pass |
| F2 dcmt0 motor 1 open loop at PWM 60, 3 s, through `map.sh` | the impeller turns; `pos1` counts; the 12-01 speed | Cam: the impeller turned. `pos1` 0 → 4972; peak 1 s mean 88.6 RPM (12-01: 87.5 and 88.0); 0 of 30 polls failed; ended braked, `mode=0,0`, no faults | pass |
| F3 flash dcmt1; `version`, `caps`, `state`, `faults`, `wdog`, `inputs 2` | major 5; the 12-01 caps; the board resets; `p1b` reads | `major=5`; caps `0101e3150000`; `mode=0,0`, no faults; `wdog 0000000000`; `p1b` 901 (liquid in the beam, as on 12-01) | pass |
| F4 dcmt0 `version` after dcmt1's flash | still answers | `major=5` | pass |

## Raw Output

All in [`assets/2026-12-02-rig-reflash/`](assets/2026-12-02-rig-reflash/):

- [`console.txt`](assets/2026-12-02-rig-reflash/console.txt): the builds' summary and every board read, copied from the console.
- [`map-d0m1.out`](assets/2026-12-02-rig-reflash/map-d0m1.out) and [`d0m1-speedlog.txt`](assets/2026-12-02-rig-reflash/d0m1-speedlog.txt): step F2.
- [`map.sh`](assets/2026-12-02-rig-reflash/map.sh): what ran for F2.

## Not Checked

- The watchdog fix itself (feastorg/bread-slice-core#6). It shows only over a long, polled idle: the trip it fixes latched after 29 min, polled every 2.5 s with a 10 s lease. The rig's soak after this reflash is the check.
- dcmt0's speed loop after the reflash, which would need the feedforward resent after the reset. The firmware's code is unchanged from `f036781` apart from the dependency.
- dcmt0's pump and dcmt1's motors.

## Notes

- **CPR.** The flash list first named dcmt0 with `-DMOTOR1_CPR=672`. It was built with the default 848 instead, which is measured on this motor (#103) and assumed by the rig's feedforward; see the 12-01 record's CPR note.
- **The RLHT** at 0x13 was reflashed in the same session, from Slice_RLHT `257af38` with bread-slice-core 0.2.1; Slice_RLHT records it.
