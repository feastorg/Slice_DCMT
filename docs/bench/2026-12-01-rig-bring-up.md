---
title: "2026-12-01: rig bring-up on module major 5"
parent: Bench Records
---

# 2026-12-01: rig bring-up on module major 5

**Status: pass.** Both DCMT boards on the bioreactor rig run the module-major-5 firmware from `main`, with each motor and input on the actuator it was wired to:

- dcmt0 drives the impeller in closed-loop speed from 30 to 200 RPM, each target's last-5 s average within 0.1 RPM of it, and its pump open loop;
- dcmt1 drives the turbidity sampler and the second pump open loop, and reads the turbidity head on port 1 terminal B;
- the turbidity head holds its reading within 4 counts over 2 minutes in clear water, below the ADC's ceiling.

**Verifies:** the per-motor modes (bread-crumbs-contracts#88) on the rig's own boards and actuators, after the bench check in the [per-motor modes record](2026-12-01-per-motor-modes.md).
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware | Slice_DCMT `f036781` (`main`, #132), bread-crumbs-contracts 0.15.0, CRUMBS 0.17.0. dcmt0: env `gen1_nano_m1enc_speed` with `-DI2C_ADR=20`, 30450 B, hex md5 `60c3ed10…`. dcmt1: env `gen1_nano_analog1` (port 1 analog, port 2 none, address 21), 18124 B, hex md5 `7ccf1ae6…` |
| Flashing | over each Nano's USB from a workstation while the board sat on the rig's backplane, avrdude `-p m328p -c arduino -b 115200`, written and verified |
| Boards | two gen1 DCMTs on classic Nanos, I2C addresses 20 (dcmt0) and 21 (dcmt1), on the rig's backplane with an RLHT at 0x13 |
| dcmt0 | motor 1: the impeller, driven by the 36PG motor from the earlier bench records, 848 counts per output turn (`MOTOR1_CPR` default, measured in #103), its encoder on the upper header J3 ("ENC 2", firmware port 1 on G1), no invert. Motor 2: a pump, no encoder |
| dcmt1 | motor 1: the turbidity sampler's crank. Motor 2: the second pump. Turbidity head output on port 1 terminal B (MCU A3, `p1b`), 15 kΩ load resistor. Terminal A unconnected |
| Controller | the rig's Raspberry Pi, I2C at 50 kHz, a venv with crumbs-i2c 0.16.2 and bread-crumbs-contracts 0.15.0 from PyPI, through [`dcmt_bench5.py`](assets/2026-12-01-per-motor-modes/dcmt_bench5.py) (md5 `ad3a895f…`, unchanged from the per-motor modes record). The rig's runtime was stopped throughout, so nothing else drove the bus |
| Runs | [`map.sh`](assets/2026-12-01-rig-bring-up/map.sh), [`sweep_d0.sh`](assets/2026-12-01-rig-bring-up/sweep_d0.sh), [`speed_d0.sh`](assets/2026-12-01-rig-bring-up/speed_d0.sh) and [`turb_d1.sh`](assets/2026-12-01-rig-bring-up/turb_d1.sh), each started detached on the controller with an exit trap that brakes both motors and sets both modes open. The workstation's network link was dropping, and this keeps a dropped link from leaving a motor running |
| Observer | Cam at the rig confirmed by eye which actuator moved in each mapping step |

## Steps and Results

Times are the controller's clock.

### dcmt0 (address 20)

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| V `version`, `caps`, `state`, `sps`, `faults`, `wdog` | module major 5; caps with closed-loop speed and motor 1's encoder only | `major=5`; caps `0103ffad0000` (level 3, flags `0xADFF`); `mode=0,0`, no faults, watchdog off | pass |
| 1 motor 1 open loop, PWM 60, 3 s (run twice) | the impeller turns; `pos1` counts; `pos2` stays 0 | Cam missed the first run and saw the impeller turn on the second. `pos1` 0 → 4858 and 4858 → 9788; peak 1 s mean 87.5 and 88.0 RPM; `pos2` 0; 0 of 30 polls failed each | pass |
| 2 motor 2 open loop, PWM 60, 3 s | the pump runs; the impeller stays still | Cam: the pump tried to move, the impeller stayed still. `pos1` held at 9788 | pass |
| 3 motor 2 open loop, PWM 255, 2 s | the pump pumps | Cam: it pumped | pass |
| 4 `ffsweep 1 30 60 90 120 150`, `MOTOR_CPR=848` | the impeller's open-loop speed against PWM, both directions | table below; 0 bad replies | pass |
| 5 `SET_SPEED_FF` raw `00d6051400000014`; `mode 2 0`; `brake 0 1`; `sp5 2 100 0`, 10 s; `sp5 2 200 0`, 10 s | the impeller holds each target; the pump stays braked open loop | table below; `mode=2,0` during the run, `m2_pwm` 0 | pass |
| 6 as step 5 at 30, 50 and 70 RPM, 10 s each, run twice | the impeller holds each low target without stalling | table below; Cam missed the first run and saw the second run smooth at all three | pass |
| 7 `ffsweep 1 180 210 255`, `MOTOR_CPR=848` | the impeller's top speed in the vessel | table below; 0 bad replies, no faults; Cam saw nothing wrong in the vessel | pass |

Cam limited the impeller to PWM 150 in the vessel for step 4, and lifted the limit for step 7 while watching.

#### Impeller open-loop sweep (step 4)

In the vessel. At each point the motor settles for 2 s, then RPM is the position change over the next 2 s.

| PWM | Forward RPM | Reverse RPM |
| --- | --- | --- |
| 30 | 41.9 | 40.0 |
| 60 | 89.3 | 91.5 |
| 90 | 133.6 | 138.2 |
| 120 | 172.7 | 180.3 |
| 150 | 211.4 | 219.6 |

Fits: forward 1.4081 RPM/PWM, static −2.2 PWM; reverse 1.4932 RPM/PWM, static 0.3 PWM. The feedforward took the reverse fit (the lower-driving of the two): static 0, 1.494 RPM/PWM, trim 20, motor 2 zeros.

#### Impeller closed-loop speed (step 5)

`SET_MODE [SPEED][OPEN]`, Kp 0.6, Ki 3.0 (the defaults), 10 s per target.

| Target RPM | Last 5 s | Within 5 % (200 ms RPM) | Within 5 % (1 s RPM) | PWM held (t ≥ 1 s) | Failed polls |
| --- | --- | --- | --- | --- | --- |
| 100 | 99.9 | 0.22 s | 1.02 s | 64–69 | 0 of 100 |
| 200 | 199.9 | 0.22 s | 1.02 s | 136–148 | 0 of 100 |

The trap ended the run with `mode=0,0`, both brakes on, no faults.

#### Impeller at low speed (step 6)

The same settings as step 5, through [`speed_low_d0.sh`](assets/2026-12-01-rig-bring-up/speed_low_d0.sh). Each cell gives run 1 / run 2. "200 ms spread" is the lowest and highest 200 ms RPM reading after the first second.

| Target RPM | Last 5 s | Within 5 % (200 ms RPM) | Within 5 % (1 s RPM) | PWM held (t ≥ 1 s) | 200 ms spread | Failed polls |
| --- | --- | --- | --- | --- | --- | --- |
| 30 | 30.0 / 30.0 | 0.22 s / 0.22 s | 1.02 s / 1.02 s | 22–25 / 21–24 | 29.3–30.8 / 29.3–30.8 | 0 of 100 each |
| 50 | 50.0 / 50.0 | 0.22 s / 0.22 s | 1.02 s / 1.02 s | 33–35 / 32–35 | 49.2–50.6 / 49.2–50.9 | 0 of 100 each |
| 70 | 69.9 / 69.9 | 0.22 s / 0.22 s | 1.02 s / 1.02 s | 44–47 / 44–47 | 69.0–70.8 / 68.9–70.8 | 0 of 100 each |

No fault latched in either run. Each ended with `mode=0,0` and both brakes on.

#### Impeller top speed (step 7)

The same method as step 4, through [`sweep_high_d0.sh`](assets/2026-12-01-rig-bring-up/sweep_high_d0.sh).

| PWM | Forward RPM | Reverse RPM |
| --- | --- | --- |
| 180 | 248.0 | 258.1 |
| 210 | 280.7 | 291.4 |
| 255 | 326.3 | 337.1 |

Full drive gives about 326 RPM forward and 337 RPM reverse in the vessel. Cam judged the speeds above PWM 150 too much for run 1, which runs the impeller at 200 RPM.

### dcmt1 (address 21)

| Step | Expected | Observed | Result |
| --- | --- | --- | --- |
| V `version`, `caps`, `state`, `faults`, `inputs 3` | module major 5; caps without closed loops; port 1 valid | `major=5`; caps `0101e3150000` (level 1, flags `0x15E3`); `mode=0,0`, no faults; inputs `valid=0x03`, `p1b` 895 | pass |
| 1 motor 1 open loop, PWM 60, 3 s (run twice) | the sampler moves | Cam missed the first run; on the second the motor whined and the sampler did not move | see step 1b |
| 1b motor 1 open loop, PWM 128, 3 s | the sampler moves | Cam: the sampler moved | pass |
| 2 motor 2 open loop, PWM 255, 2 s | the second pump pumps | Cam: it pumped | pass |
| 3 motor 1 open loop, PWM 153 (60 %), 30 s, `inputs 60` | `p1b` follows the sampler's draw | 60 reads, `p1b` 78–907 counts, median 727 | pass |
| 4 sampler stopped, `inputs 230` (about 2 minutes) | `p1b` steady with liquid in the beam | 895 ×186, 896 ×24, 897 ×14, 898 ×6: a 4-count range, no drift | pass |

The line held clear water for steps 3 and 4.

## Raw Output

All in [`assets/2026-12-01-rig-bring-up/`](assets/2026-12-01-rig-bring-up/):

- dcmt0 mapping: `map-d0m1.out`, `map-d0m1b.out` (step 1), `map-d0m2.out` (step 2), `map-d0p.out` (step 3).
- dcmt0 sweep: `sweep-d0.out` and `d0-ffsweep.txt` (step 4).
- dcmt0 speed: `speed-d0.out`, `d0-speed-100.txt` and `d0-speed-200.txt` (step 5).
- dcmt0 low speed: `speed-low-d0-run1.out`, `speed-low-d0-run2.out`, and `d0-speed-{30,50,70}-run{1,2}.txt` (step 6).
- dcmt0 top speed: `sweep-high-d0.out` and `d0-ffsweep-high.txt` (step 7).
- dcmt1 mapping: `map-d1m1.out`, `map-d1m1b.out` (step 1), `map-d1m1c.out` (step 1b), `map-d1m2.out` (step 2).
- dcmt1 turbidity: `turb-d1.out`, `d1-turb-rest-m5.txt`, `d1-turb-60pct-m5.txt` (step 3) and `d1-turb-fixed-m5.txt` (step 4).
- `map.sh`, `sweep_d0.sh`, `speed_d0.sh`, `speed_low_d0.sh`, `sweep_high_d0.sh` and `turb_d1.sh`: what ran. The scripts wrote the logs as `.log`; they are stored here as `.txt`.

The V rows were read from the commands' own output; they are quoted in the tables.

## Not Checked

- Speeds below 30 or above 200 RPM in closed loop on the impeller.
- The impeller under a stall, and a hardware e-stop.
- The rig's runtime driving the boards. It runs on the released bread-crumbs-contracts 0.15.0 after this check.
- The turbidity head's clear-water level against culture, and a faster input logger.

## Notes

- **Feedforward is not stored.** `SET_SPEED_FF` lives in RAM, so the controller must send it after each dcmt0 reset, before it sets speed mode.
- **The impeller's open-loop curve bends down with speed:** 1.58 RPM/PWM from PWM 30 to 60, 1.29 from 120 to 150, forward. This is the vessel's drag; the same motor with a free shaft gave 1.9–2.0 RPM/PWM on the bench (11-29 record). The loop held both targets with a 20-PWM trim, so the linear fit was close enough at 100 and 200 RPM. Above PWM 180 each PWM step adds only about 1.0 RPM (step 7).
- **The feedforward limits closed-loop speed to about 250 RPM.** The speed loop's output is the feedforward plus a PI trim bounded to ±20 PWM (`globals.h`, `main.cpp`). The feedforward here assumes 1.494 RPM/PWM, so at 300 RPM it gives about PWM 201 and the loop can reach 221, short of the about 229 that 300 RPM needs (step 7). 250 RPM needs about PWM 182 against a limit of about 187. Above about 250 RPM, the feedforward needs refitting over the full range, or a wider trim. 350 and 400 RPM are out of reach on this motor at 12 V.
- **Pump and sampler duty.** The pumps are run at 0 or 255. The sampler's crank needs about 50 % duty to start: at PWM 60 it only whined.
- **Reading the turbidity input.** With the sampler running, `p1b` shows three levels: about 895 counts (4.37 V) with liquid in the beam, dips to 0.05–0.4 V as the meniscus crosses, and about 503 (2.46 V) with air. The air level comes from runs earlier the same day on Slice_DCMT `705abf7`; step 3 here never stopped on it. The clear-water level of 895–898 is above the 850–880 a head is usually tuned to for clear water, but about 125 counts below the ADC's ceiling, so it is not saturated. Culture should read lower.
- **`p1a` tracks `p1b`.** Terminal A is unconnected. The firmware alternates its conversions between A2 and A3, so the floating A2 most likely keeps the charge A3 left. Its readings are not a signal.
- **CPR.** dcmt0 was first planned with `-DMOTOR1_CPR=672`, an unmeasured figure; the datasheet's 12 PPR × 4 × 1:19 would be 912. It was built and flashed with the default 848, measured on this motor on 2026-11-02 (#103). No board ran the 672 build.
- **The RLHT** at 0x13 was reflashed in the same session, from Slice_RLHT. It answered its version, caps and state with no faults and did not heat.
