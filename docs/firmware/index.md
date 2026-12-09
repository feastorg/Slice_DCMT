---
title: "Firmware"
permalink: /firmware/
description: "How the firmware is structured, what each pass of the loop does, the per-motor modes and the holds, as diagrams."
---

How the DCMT firmware in `firmware/` fits together, drawn. The
[Architecture Overview](../architecture.md) lists the pins and power, the
[firmware README](https://github.com/feastorg/Slice_DCMT/blob/main/firmware/README.md)
the serial commands, and `bread-crumbs-contracts` (`dcmt_ops.h`) the wire
format. The position and speed loops themselves are
[DCMotorServo](https://github.com/feastorg/dcmotorservo)'s, whose
[control.md](https://github.com/feastorg/dcmotorservo/blob/main/docs/control.md)
gives their equations and block diagrams.

## Structure

The CRUMBS handlers run in the I2C interrupt and only write the shared
command state. The main loop copies the fields it needs in short
interrupt-masked windows, under about 10 µs, and acts on the copy, so a
handler never drives a motor itself. Serial commands, read one line per pass
of the main loop, write the same state and pass the same hold checks.

![The firmware's parts: the BREAD controller talks I2C to the CRUMBS handlers, which write the shared state; the main loop and the shared state exchange a snapshot; the e-stop feeds the main loop, which runs motor 1's and motor 2's loops; each loop sends PWM to its driver (an LMD18200 on G1 and G2) and motor and reads back the encoder count. The handlers, shared state, main loop and motor loops run on the Nano or Nano Every.](figures/structure.svg)

`setup()` enables the e-stop input, starts CRUMBS and registers the
handlers, starts both drivers at zero output, then samples the e-stop for
one second before it enables the 1 s AVR watchdog. Each pass of `loop()`
then runs, in order:

![One pass of loop(): starvation guard on the Nano Every, AVR watchdog reset, e-stop, status LED, command watchdog, motor control, stall faults, analog inputs, one serial line, debug output.](figures/loop.svg)

## Motor control

One pass of `motorControlLogic()`. Holds come first and brake both motors.
Otherwise each motor runs its own mode.

![Motor control: if a hold is in force, brake both motors and keep the setpoints on the encoders. Else if either mode is not built, set both to open loop and braked. Else apply mode changes, run motor 1 and then motor 2 in its mode, and publish positions and speeds.](figures/motor-control.svg)

Each motor on that pass:

![One motor: if its brake is set, stop its loop and brake. Else by mode: open loop writes the PWM; position calls moveTo() and servo.run(); speed calls setSpeedRPM() and tacho.run().](figures/motor-mode.svg)

The position servo is capped at `DCMT_SERVO_MAX_PWM` (150) and the speed
loop at `DCMT_SPEED_MAX_PWM` (255). `SET_SPEED_FF` sends the feedforward
slope in output RPM per PWM step, x1000, and the firmware turns it into the
library's encoder counts/s per PWM step with that motor's CPR:

```text
kv = (rpm_per_pwm_x1000 / 1000) * CPR / 60
```

## Modes

`SET_MODE` sets both motors' modes in one frame, `[mode1][mode2]`. Each motor
can be in a different mode, and a refused frame changes neither. Leaving
open loop zeroes that motor's PWM.

![The modes: SET_MODE moves a motor between OpenLoop, Position and Speed in any direction; it starts in OpenLoop.](figures/modes.svg)

| Command | Refused with | When |
| --- | --- | --- |
| `SET_MODE` | `NOT_BUILT` | a closed mode for a motor whose port is not an encoder, or speed in a build without the speed loop |
| `SET_MODE` | `UNDEFINED_VALUE` | a mode value the contract does not define |
| `SET_OPEN_LOOP` | `WRONG_MODE` | a nonzero PWM for a motor in a closed mode; neither PWM is applied |
| `SET_OPEN_LOOP`, `SET_MODE`, `SET_SETPOINT`, or a `SET_BRAKE` release | `ESTOP`, `WATCHDOG_TRIP`, `FAULT` | while that hold is in force, in that order of precedence; engaging a brake is always accepted |

## Holds and faults

Three things stop both motors: a held e-stop, a command-watchdog trip and a
latched stall fault. Each brakes both motors, zeroes the PWM commands and
speed setpoints, and keeps the position setpoints on the encoders while the
shafts coast. The e-stop holds while pressed. The watchdog trip clears with
`CLEAR_WATCHDOG_TRIP` or serial `WDCLEAR`, the fault with `CLEAR_FAULTS` or
serial `FAULTCLEAR`. The holds can overlap, and clearing one does not lift
the others. Nothing resumes when a hold ends: the controller sends new
commands. A motor whose brake is still set keeps its position setpoint on
its encoder until that brake is released or a position `SET_SETPOINT`
arrives, so `SET_BRAKE(0, 0)` after a clear holds position rather than
driving back to the old target.

The command watchdog is off at boot. `SET_WATCHDOG` arms it, or a build
with `DCMT_WATCHDOG_BOOT_MS` arms it from the start. Armed plainly, any
valid command frame, state poll or serial line feeds it. Armed as a
commands-only lease, only `SET_OPEN_LOOP`, `SET_BRAKE`, `SET_MODE`,
`SET_SETPOINT` and `SET_WATCHDOG` do, so it trips while state polls still
arrive.

![The holds: from Running, a press goes to EStop, which returns on release; a lapsed watchdog goes to WatchdogTrip, which returns on CLEAR_WATCHDOG_TRIP; a stall goes to StallFault, which returns on CLEAR_FAULTS.](figures/holds.svg)

On G2 the status LED shows the hold: red while the e-stop is held, amber
for a watchdog trip or a stall fault, green otherwise, and blue through the
boot wait. G1 has no status LED.

A stall is the library's: a motor in closed loop driven for `DCMT_STALL_TIMEOUT_MS`
(1000 ms) without moving `DCMT_STALL_MIN_COUNTS` (4) encoder counts. The
library brakes that motor, and the firmware latches the fault and holds both
until `CLEAR_FAULTS`, `FAULTCLEAR` or a reboot.

## Builds

One PlatformIO environment per board generation, MCU and port wiring, for
G1 and G2 only: the G3 board in `hardware/` has no firmware profile yet. Each
port is built as an encoder, an analog input or nothing, and a motor runs
closed loop only when its port is an encoder.

| Environments | Port 1 | Port 2 | Loops built |
| --- | --- | --- | --- |
| `gen1_nano`, `gen2_nano` | encoder | encoder | position |
| `gen1_nanoevery`, `gen2_nanoevery` | encoder | encoder | position, speed |
| `gen1_nano_speed`, `gen2_nano_speed` | encoder | encoder | position, speed |
| `gen1_nano_m1enc_speed` | encoder | none | position, speed, motor 1 only |
| `*_noenc` | none | none | open loop only |
| `*_analog1` | analog | none | open loop only |

[Hardware Revisions](../hardware-revisions.md) maps each generation to its
pins.
