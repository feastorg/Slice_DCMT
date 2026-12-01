---
title: "2026-12-01: per-motor modes, one encoder"
parent: Bench Records
---

# 2026-12-01: per-motor modes, one encoder

**Status: pass.** On a gen1 DCMT with a classic Nano and one encoder, the module-major-5 firmware (bread-crumbs-contracts#88, #89) runs motor 1 in closed-loop speed while motor 2 stays open loop:

- with one encoder, the speed loop keeps its counts within about 3 % up to about 5600 counts/s, where two encoders lost about 28 % (11-29 record);
- motor 2 runs open loop while motor 1 holds its speed;
- every refusal the design states holds on hardware: an open-loop PWM to a motor in a closed mode, and a closed mode for the motor without an encoder;
- a lease trip brakes both motors and keeps both modes, and one `SET_MODE` frame takes both motors back to open loop.

**Verifies:** bread-crumbs-contracts#88 on hardware, for dcmt0's impeller (closed-loop speed) and pump (open loop).
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware | Slice_DCMT `f594f68` (feat/per-motor-modes), env `gen1_nano_m1enc_speed` (port 1 encoder, port 2 none, speed loop) with `-DDCMT_PORT1_ENCODER_INVERT=1`. 30520 of 30720 B flash (99.3 %), 1293 B RAM, hex md5 `076bb7b7…`. bread-crumbs-contracts `2b4ae60` (#89, merged as `a958509`), CRUMBS 0.17.0, DCMotorServo 2.0.1, bread-slice-core 0.2.0 |
| Flashing | over the Nano's USB from a workstation, avrdude `-p m328p -c arduino -b 115200`, written and verified |
| Board | gen1 DCMT on a classic Nano, I2C address 21, the board from the 11-29 and 11-30 records |
| Motors | motor 1: the 36PG bench motor, 848 counts per output turn, on the upper header J3 (firmware motor 1 on G1), shaft free. Motor 2: none; its PWM is read from GET_STATE |
| Speed settings | Kp 0.6, Ki 3.0 (the defaults), `DCMT_SPEED_MAX_PWM` 255, feedforward static 7, 2.002 RPM/PWM, trim 20 (the 11-29 sweep), motor 2 zeros |
| Controller | Raspberry Pi 4, I2C at 50 kHz, a venv with crumbs-i2c 0.16.2 and the #89 branch's wheel, through [`dcmt_bench5.py`](assets/2026-12-01-per-motor-modes/dcmt_bench5.py) (md5 `ad3a895f…`): `dcmt_bench4.py` with `mode M1 [M2]` and `mode=m1,m2` in the state line |
| Runs | [`sweep.sh`](assets/2026-12-01-per-motor-modes/sweep.sh) and [`steps.sh`](assets/2026-12-01-per-motor-modes/steps.sh), each started detached on the controller with an exit trap that brakes both motors and sets both modes open. The workstation's network link was dropping, and this keeps a dropped link from leaving a motor running |

## Steps and Results

Times are the controller's clock.

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| V `version`, `caps`, `state`, `faults`, `wdog` | module major 5; caps with closed-loop speed and motor 1's encoder only | `major=5`; caps `0103ffad0000` (level 3, flags `0xADFF`: closed position and speed, feedforward, faults, `DCMT_CAP_ENCODER_M1`; bit 16 and bit 9 clear); `mode=0,0`, no faults, watchdog off | pass |

### Speed ceiling with one encoder (step 1)

`SET_MODE [SPEED][OPEN]`, motor 2 braked, 6 s per target. "Fit" is the 11-29 open-loop sweep's forward fit (1.9175 RPM/PWM above 9.2) at the PWM the loop held.

| Target RPM | Last 5 s | PWM held | Fit at that PWM | Short by | Two encoders (11-29) | Failed polls |
| --- | --- | --- | --- | --- | --- | --- |
| 100 | 100.1 | 58–62 | ≈ 99 | — | — | 0 of 60 |
| 200 | 200.1 | 111–116 | ≈ 200 | — | — | 0 of 60 |
| 300 | 299.5 | 159–177 | ≈ 304 | ≈ 1.6 % | ≈ 1–2 % | 0 of 60 |
| 350 | 348.5 | 188–202 | ≈ 356 | ≈ 2 % | ≈ 5 % | 0 of 60 |
| 400 | 394.6 | 216–227 | ≈ 406 | ≈ 3 % | ≈ 28 % | 0 of 60 |
| 450 | 426.5 | 241–252, at feedforward plus the trim bound | ≈ 454 | ≈ 6 % | ≈ 38 % | 0 of 60 |

The fit gives an estimate of the true speed, not a measurement of it: no tachometer was used.

### Per-motor modes (steps 2–6)

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| 2 `mode 2 0`, `sp5 2 300 0`, `brake 0 0`, `open 0 60`, 8 s | motor 2 driven open loop; motor 1 holds 300 RPM | `m2_pwm` 60 throughout; motor 1 last-5 s 299.5 RPM, PWM 159–177, within 5 % at 0.22 s; 0 of 80 polls failed | pass |
| 3 `open 50 60` with motor 1 in speed | refused `WRONG_MODE`; motor 2 unchanged | status 2 reason 6; `m2_pwm` 60, motor 1 still ≈300 RPM | pass |
| 4 `mode 2 2`, then `mode 1 1` | refused `NOT_BUILT` (motor 2 has no encoder); modes unchanged | status 2 reason 5 each; `mode=2,0` after both | pass |
| 5 `wdl 1000 0`, 1.6 s with no frames; `wdog`, `state`, `sps`; `clear`, `wd 0` | both motors braked; modes kept | `wdog 01e8030101`; flags 0x06, both PWMs 0, `mode=2,0`; setpoints: position at the encoder (221030), speed 0,0. After the clear: still braked, `mode=2,0` | pass |
| 6 `sp5 2 300 0`, `brake 0 1`, `watch 3`; then `mode 0 0` | motor 1 runs again; one frame stops its loop | ≈300 RPM again (PWM 161–175); after `mode 0 0`, `m1_pwm` 0 at the next poll, `mode=0,0`, position 238173 and unchanged 1.3 s later | pass |

No step latched a fault. The board ended braked, `mode=0,0`.

## Raw Output

All in [`assets/2026-12-01-per-motor-modes/`](assets/2026-12-01-per-motor-modes/):

- [`sweep-summary.txt`](assets/2026-12-01-per-motor-modes/sweep-summary.txt) and `sweep-100.txt` … `sweep-450.txt`: step 1.
- [`steps-2-6.txt`](assets/2026-12-01-per-motor-modes/steps-2-6.txt) and [`step2.txt`](assets/2026-12-01-per-motor-modes/step2.txt): steps 2–6.
- [`sweep.sh`](assets/2026-12-01-per-motor-modes/sweep.sh), [`steps.sh`](assets/2026-12-01-per-motor-modes/steps.sh) and [`dcmt_bench5.py`](assets/2026-12-01-per-motor-modes/dcmt_bench5.py): what ran.

V was read from the commands' own output; it is quoted in the table.

## Not Checked

- A second motor on port 2: motor 2's PWM was read from GET_STATE, with nothing connected.
- dcmt0's own build and its impeller. The [rig bring-up record](2026-12-01-rig-bring-up.md) checked them the same day, with `-DI2C_ADR=20`, the default `MOTOR1_CPR` 848 and no invert (30450 B). The `-DMOTOR1_CPR=672` build first planned for dcmt0 was never flashed.
- Position mode on motor 1 with motor 2 open.
- A hardware e-stop, and a stall in speed mode.
- The gen2 Nano Every.

## Notes

- **Flash.** `gen1_nano_m1enc_speed` is 30520 B with port 1 inverted (200 B free) and 30450 B as dcmt0 builds it (270 B free).
- **Why one encoder counts further.** On the classic Nano the encoder pins are polled once per loop pass. With port 2 built as none, the loop no longer reads a second encoder or runs a second servo and tacho, so each pass is shorter and fewer steps are missed. This is inferred from the PWM held against the open-loop fit, as on 11-29; the loop pass time was not measured.
