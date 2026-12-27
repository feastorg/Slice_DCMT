---
title: Bench Records
permalink: /bench/
has_children: true
---

# Bench Records

Results of testing this Slice's firmware on real hardware, one file per bench
session. Host tests (`firmware/test/host`) cover the firmware's logic; these
records cover what it does on a board.

## Writing a Record

Copy the [template](https://github.com/feastorg/bread-infra/blob/main/templates/bench-record.md)
to `docs/bench/YYYY-MM-DD-<short-slug>.md`. A record should let someone who
wasn't there tell what was tested and how far to trust it:

- the date, who ran it, the firmware commit and env, and the board and MCU;
- the rig: the controller, the link (serial or I2C), and what is on the outputs;
- each step with what you expected, what you saw, and pass, fail or skipped;
- the raw output, pasted or attached;
- what wasn't checked.

On G3 a jumper from D2 to GND only shows the sketch a stop, it does not stop the
driver. Test the e-stop at J1 pin 6.

Add the record's row below in the same PR, and link it from the issue or PR it
verifies. The full guide is
[Bench Records](https://github.com/feastorg/bread-infra/blob/main/spec/slice/bench-records.md)
in bread-infra.

## Records

| Date | Record | Firmware | Boards | Result |
| --- | --- | --- | --- | --- |
| 2026-10-20 | [GET opcodes, type check and status LED](2026-10-20-get-opcodes-and-status-led.md) (backfill) | `cbb8313`, `8a0604b` | gen1 Nano ×2, gen2 Nano, gen2 Nano Every | pass; D5 timing not scoped |
| 2026-10-22 | [Applied PWM, watchdog, e-stop and library fixes](2026-10-22-applied-pwm-and-library-fixes.md) | `4254ea5`; `4254ea5` + DCMotorServo `cc8bad6`, lmd18200 `b11192a` | gen2 Nano, gen2 Nano Every | pass; serial blocks not run; current-sense zero offset |
| 2026-10-24 | [bread-slice-core, lead cap, serial and gen1](2026-10-24-core-and-serial.md) | `720879b` | gen2 Nano Every, gen1 Nano | pass; gen2 Nano not run |
| 2026-10-25 | [Setpoint loops, the e-stop release and the watchdog lease](2026-10-25-setpoint-loop-lease.md) | `718a41f` | gen2 Nano Every | pass |
| 2026-10-31 | [Opcode refusal and reply integrity](2026-10-31-refusal-and-bus.md) | `c3e6fca` | gen2 Nano Every, gen2 Nano | pass; no motor steps |
| 2026-11-01 | [Stall latch, closed-loop speed and the amber LED](2026-11-01-stall-speed-amber.md) | `6a8df02` | gen2 Nano Every | pass, with three findings: a bus hang, a small-step stall latch, M2 overshoot |
| 2026-11-02 | [The I2C lockup, its fix, and counts per turn](2026-11-02-bus-lockup-and-cpr.md) | `6a8df02`, `b73133a` (#107), `29b9bdf` (#109) | gen2 Nano Every | #101 reproduced and fixed under injection; 848 counts per turn; #105 seen on the bench |
| 2026-11-05 | [Analog inputs on the encoder header](2026-11-05-analog-inputs.md) | `b77311c` (#114), `gen1_nano_analog1` | gen1 Nano | pass: known voltages, motor switching, turbidity head from clear water to 10 g/L kaolin |
| 2026-11-07 | [The feedforward speed loop, and a position-mode fix](2026-11-07-speed-ff-and-position.md) | `c276d88` (#116); with DCMotorServo #30 | gen2 Nano Every | pass, 10–150 RPM; a position stuck stop (fixed in DCMotorServo 2.0.1), about 1 % CRC failures with both motors, a steady-load stall (#102) |
| 2026-11-29 | [The speed loop on a gen1 classic Nano](2026-11-29-gen1-nano-speed-loop.md) | `248aeb5` (#125), `gen1_nano` with the speed loop and port 1 inverted | gen1 Nano | pass to 300 RPM; counts lost above about 300 in speed mode, the speed loop capped by `DCMT_SERVO_MAX_PWM`, 0.82 % cut-short replies |
| 2026-11-30 | [Module major 4, 32-bit positions](2026-11-30-module-major-4.md) | `0bf5b2e` (bread-crumbs-contracts#73), `gen1_nano_speed` with port 1 inverted; the port-2-only build | gen1 Nano | pass: positions past ±32767 in open loop, speed and position mode, the 9-byte SET_SETPOINT and its refusals, a hold at 99996 counts, per-motor encoder caps |
| 2026-12-01 | [Per-motor modes, one encoder](2026-12-01-per-motor-modes.md) | `f594f68` (bread-crumbs-contracts#88), `gen1_nano_m1enc_speed` with port 1 inverted | gen1 Nano | pass: motor 1 in speed with motor 2 open loop, the speed loop within about 3 % to about 5600 counts/s with one encoder, the per-motor refusals, a lease trip keeping both modes |
| 2026-12-01 | [Rig bring-up on module major 5](2026-12-01-rig-bring-up.md) | `f036781`, `gen1_nano_m1enc_speed` (dcmt0) and `gen1_nano_analog1` (dcmt1) | gen1 Nano ×2 | pass: each motor and input on its rig actuator, the impeller holding 30 to 200 RPM in closed-loop speed, the turbidity head steady within 4 counts |
| 2026-12-02 | [Rig reflash with bread-slice-core 0.2.1](2026-12-02-rig-reflash.md) | `09c9779`, `gen1_nano_m1enc_speed` (dcmt0) and `gen1_nano_analog1` (dcmt1) | gen1 Nano ×2 | pass: both answer on bread-slice-core 0.2.1; the impeller turns at the 12-01 speed; the watchdog fix not exercised |
| 2026-12-14 | [Hardware I2C, added pull-ups and software I2C on the shifted bus](2026-12-14-i2c-controller-comparison.md) | `e22d915`, `gen2_nanoevery` | gen2 Nano Every | complete: hardware I2C lost 13.9 % and 14.5 % of GET_STATE replies with or without 4.7 kΩ pull-ups; `i2c-gpio` lost 0 of 1323 and 1392 (#145) |
