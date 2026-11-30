---
title: "2026-11-30: module major 4, 32-bit positions"
parent: Bench Records
---

# 2026-11-30: module major 4, 32-bit positions

**Status: pass.** On a gen1 DCMT with a classic Nano, the module-major-4 firmware (bread-crumbs-contracts 0.14.0, bread-crumbs-contracts#73, bread-crumbs-contracts#87):

- carries encoder positions past ±32767 counts in both directions, in open loop, speed mode and position mode;
- takes the 9-byte `SET_SETPOINT` and refuses every out-of-range, undefined-loop and old-form frame as the contract states;
- holds where the shaft is after a watchdog trip at 99996 counts, where major 3 drove it back toward 32767;
- advertises each motor's encoder in `GET_CAPS`, including a build with port 1 empty.

One finding, unscoped: with nothing on port 2's header, its count moved by 2 while motor 1 ran (Notes). On the rig, dcmt0 has its encoder connected there.

**Verifies:** bread-crumbs-contracts#73 (bread-crumbs-contracts#85, bread-crumbs-contracts#87) on hardware, before the 0.14.0 tag.
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware A | Slice_DCMT `0bf5b2e` (feat/dcmt-major-4-73, main merged in), env `gen1_nano_speed` with `-DDCMT_PORT1_ENCODER_INVERT=1`. 30100 B flash (98.0 %), 1303 B RAM, hex md5 `2242dd6e…`. bread-crumbs-contracts 0.14.0 from its release branch (`0977071`, #85 and bread-crumbs-contracts#87; not yet tagged), CRUMBS 0.17.0, DCMotorServo 2.0.1, LMD18200 0.1.5, bread-slice-core 0.2.0 |
| Firmware B | Firmware A's commit, env `gen1_nano` with `-DDCMT_PORT1_INPUT=DCMT_INPUT_NONE -DDCMT_PORT2_INPUT=DCMT_INPUT_ENCODER` (the port-2-only configuration of the dcmt0 build, at I2C address 21). 18384 B flash. Step K only |
| Flashing | over the Nano's USB from a workstation, avrdude `-p m328p -c arduino -b 115200`, written and verified |
| Board | gen1 DCMT on a classic Nano, I2C address 21, the board from the 11-29 record |
| Motors | motor 1: the 36PG bench motor, 848 counts per output turn, on the upper header J3 (firmware motor 1 on G1), shaft free. Motor 2: none, nothing on its header |
| Speed settings | Kp 0.6, Ki 3.0 (the defaults), `DCMT_SPEED_MAX_PWM` 255 (#126), feedforward static 7, 2.002 RPM/PWM, trim 20 from the 11-29 sweep, sent in step E |
| Controller | Raspberry Pi 4, I2C at 50 kHz, a venv with crumbs-i2c 0.16.2 and bread-crumbs-contracts 0.14.0 (the release branch's wheel), through [`dcmt_bench4.py`](assets/2026-11-30-module-major-4/dcmt_bench4.py) (md5 `dbceb268…`). It is `dcmt_bench.py` (md5 `61a4726a…`) moved to major 4: GET_STATE's flags in place of `brakes`/`estop`, `sps` for GET_SETPOINTS, the 9-byte SET_SETPOINT for `sp`, `sp5`, `home` and `speedto`, and no position clamp |
| Lease | armed only for step D, to trip it |

## Steps and Results

Times are the controller's clock.

### Identity

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| V1 firmware A: `version`, `caps`, `state`, `sps`, `faults`, `wdog` | module major 4; caps without bit 9, with bits 15 and 16 | `major=4, minor=0, patch=0`; caps `0103ffad0100` (level 3, flags `0x1ADFF`: bit 9 clear, `DCMT_CAP_ENCODER_M1` and `M2` set, feedforward set); flags 0x00, positions 0, setpoints 0, no faults, watchdog off | pass |

### Setpoints (open loop, nothing moves)

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| A1 `sp5 1 16777215 -16777215` | the position range's ends are applied | status 1; `sps` reads pos 16777215, −16777215 | pass |
| A2 `sp5 1 16777216 0`; `sp5 1 5 -16777216` | refused `UNDEFINED_VALUE`, nothing stored for either motor | status 2 reason 4 each; `sps` unchanged | pass |
| A3 `sp5 2 32768 0`; `sp5 2 300 -300` | the first refused, the second applied to the speed loop only | status 2 reason 4; then status 1, `sps` pos unchanged, spd 300, −300 | pass |
| A4 `sp5 3 1 1` | undefined loop refused | status 2 reason 4 | pass |
| A5 `raw 0x04 01000000`; `raw 0x04 0101000100` (the major-3 4- and 5-byte forms) | refused `MALFORMED` | status 2 reason 1 each; `sps` unchanged | pass |
| A6 `sp5 1 0 0`, `sp5 2 0 0` | applied | status 1; `sps` all 0 | pass |

### Motion past ±32767

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| B open loop, M1 PWM 150 for 10 s | the position passes +32767 and keeps counting | 1058 at 0.02 s, 31533 at 8.02 s, 40691 at the stop. Last-5 s mean 272.3 RPM across the crossing (the 11-29 sweep: 271.0 at PWM 150). 0 of 100 polls failed | pass |
| C `home 100000 0` with `watch` alongside | reached; PWM never above 150 (`DCMT_SERVO_MAX_PWM`) | reached 99993 after 15.8 s; max \|m1_pwm\| 150; `sps` pos 100000 | pass |
| D position mode at 99996, brakes released; `wdl 1000 0`, 1.5 s with no frames; `wdog`, `state`, `sps`; `clear`, `wd 0`, `brake 0 0`, `watch 3` | the trip brakes and moves the setpoint to the encoder; the release holds there | `wdog 01e8030101` (tripped, 1 trip); flags 0x06, pos 99996; `sps` pos 99996. After the release: flags 0x00, pos 99996, PWM 0 throughout the 3 s; `sps` still 99996 | pass |
| E1 `raw 0x06 07d2071400000014`, speed mode, `sp5 2 300 0`, 7 s | within 1 % | within 5 % at 0.22 s; last-5 s mean 299.3 RPM; PWM 164 and 166 at the two rows sampled here (the log has every poll); 0 of 70 polls failed | pass |
| E2 `sp5 2 -300 0`, 40 s | within 1 %; the position passes 0 and −32767 | within 5 % at 0.22 s; last-5 s mean −299.6 RPM; position 131268 at the start, 4282 at 30 s, −16904 at 35 s, −39732 at the stop. 0 of 400 polls failed | pass |

No step latched a fault.

### Port 2 only (firmware B)

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| K `version`, `caps`, `state`; `brake 0 1`, `open 100 0`, `watch 3`; `mode 1` | caps level 1 with motor 2's encoder bit only; motor 1 driven with its position reading 0; position mode refused | `major=4`; caps `0101e3050100` (level 1, flags `0x105E3`: bit 16 set, bit 15 clear). m1_pwm 100 for about 3.5 s with pos1 0 throughout. `mode 1` refused, reason 5 (`NOT_BUILT`) | pass for the caps, pos1 and the refusal; **finding:** pos2 moved 0 → 2 with nothing on port 2, unscoped noise, not a pass (Notes) |

Firmware A was flashed back afterwards: major 4, caps `0103ffad0100`.

## Raw Output

All in [`assets/2026-11-30-module-major-4/`](assets/2026-11-30-module-major-4/):

- [`ol-150.txt`](assets/2026-11-30-module-major-4/ol-150.txt): B.
- [`pos.txt`](assets/2026-11-30-module-major-4/pos.txt) and [`posw.txt`](assets/2026-11-30-module-major-4/posw.txt): C, the move and the PWM changes `watch` saw.
- [`speed-300.txt`](assets/2026-11-30-module-major-4/speed-300.txt) and [`speed-n300.txt`](assets/2026-11-30-module-major-4/speed-n300.txt): E1 and E2.
- [`dcmt_bench4.py`](assets/2026-11-30-module-major-4/dcmt_bench4.py) and [`replylog4.py`](assets/2026-11-30-module-major-4/replylog4.py): the major-4 bench scripts.

V1, A, D and K were read from the commands' own output, which isn't kept as a file. It is quoted in the tables.

## Not Checked

- A hardware e-stop press. The hold was checked through a watchdog trip (D). The e-stop has its own hold block in `main.cpp`, which stores the setpoints the same way; past i16 it is covered by `test_hold_past_i16` on the host.
- The gen2 Nano Every, and any board with two motors.
- Position targets near ±2^24: C went to 100000.
- The i32 wrap itself: at about 4200 counts/s it is about 140 hours away. `test_setpoint_loop` checks GET_STATE at the i32 extremes on the host.
- A bus capture (replylog) at this firmware. GET_STATE is one byte shorter than major 3's; the speed runs' 470 polls all passed.

## Notes

- **pos2 moved with nothing on port 2 (K).** Firmware B builds an encoder on port 2's pins (A0/A1, with pull-ups) and nothing is connected there. While motor 1 ran at PWM 100, pos2 read 1, then 2. The likely cause is switching noise coupling into the floating inputs, but it was not scoped. A port built as an encoder should have an encoder on it; on dcmt0, port 2 carries the sampler's encoder.
- **Flash.** `gen1_nano_speed` with port 1 inverted is 30100 of 30720 B (620 B free), and `gen2_nano_speed` 30328 B (392 B free), with major 4 and #126 together.
