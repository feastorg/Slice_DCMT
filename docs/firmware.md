---
title: "Firmware"
description: "How the firmware is structured, what each pass of the loop does, the per-motor modes and the holds, as diagrams."
---

How the DCMT firmware in `firmware/` fits together, drawn. The
[Architecture Overview](architecture.md) lists the pins and power, the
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
handler never drives a motor itself.

```mermaid
flowchart TB
    C["BREAD controller"]
    subgraph MCU["Nano / Nano Every"]
        H["CRUMBS handlers<br/>(I2C interrupt)"]
        S[("shared<br/>command state")]
        L["main loop:<br/>modes, holds,<br/>stall faults"]
        M1["motor 1:<br/>DCMotorServo,<br/>DCMotorTacho"]
        M2["motor 2:<br/>DCMotorServo,<br/>DCMotorTacho"]
    end
    D["LMD18200 drivers,<br/>motors 1 and 2"]
    ENC["encoders, or analog<br/>inputs, ports 1 and 2"]
    E["e-stop, D2"]

    C -- "I2C: SET_MODE,<br/>SET_OPEN_LOOP, SET_SETPOINT,<br/>SET_BRAKE, SET_PID, ..." --> H
    H -- "GET_STATE<br/>reply" --> C
    H -- write --> S
    S -- "masked<br/>snapshot" --> L
    L -- "positions,<br/>speeds" --> S
    L --> M1 & M2
    M1 & M2 -- "PWM, brake" --> D
    ENC --> M1 & M2
    E --> L
```

`setup()` enables the e-stop input, starts CRUMBS and registers the
handlers, starts both drivers at zero output, then samples the e-stop for
one second before it enables the 1 s AVR watchdog. Each pass of `loop()`
then runs, in order:

```mermaid
flowchart TD
    S(["loop()"]) --> SG["interrupt-starvation<br/>guard (Nano Every)"]
    SG --> W["reset the AVR watchdog"]
    W --> E["e-stop: pressed brakes<br/>both motors"]
    E --> LED["status LED"]
    LED --> WD["command watchdog:<br/>a trip brakes both,<br/>zeroes PWM and speed"]
    WD --> MC["motor control"]
    MC --> F["stall faults:<br/>a library stall<br/>latches a fault"]
    F --> A["analog inputs<br/>(builds with them)"]
    A --> SER["one serial<br/>command line"]
    SER --> DBG["debug output"]
```

## Motor control

One pass of `motorControlLogic()`. Holds come first and brake both motors.
Otherwise each motor runs its own mode.

```mermaid
flowchart TD
    S(["motorControlLogic()"]) --> SN["snapshot modes, brakes,<br/>PWMs and setpoints"]
    SN --> H{{"e-stop held,<br/>watchdog tripped<br/>or fault latched?"}}
    H -- yes --> HB["stop both loops,<br/>brake both,<br/>position setpoints<br/>follow the encoders"]
    H -- no --> V{{"both modes<br/>runnable in<br/>this build?"}}
    V -- no --> FO["both open loop,<br/>both braked"]
    V -- yes --> T["a motor whose mode changed:<br/>stop its loops, set its<br/>PWM cap, start the new<br/>loop from the stored setpoint"]
    T --> R["each motor, in its mode<br/>(below)"]
    R --> P["publish positions<br/>and speeds"]
```

Each motor on that pass:

```mermaid
flowchart TD
    S(["one motor"]) --> M{{"mode?"}}
    M -- open loop --> OB{{"brake<br/>set?"}}
    OB -- yes --> OB1["brake"]
    OB -- no --> OW["write the<br/>SET_OPEN_LOOP PWM"]
    M -- "closed loop,<br/>position" --> PB{{"brake<br/>set?"}}
    PB -- yes --> PB1["servo.stop(),<br/>brake"]
    PB -- no --> PR["servo.moveTo(setpoint),<br/>servo.run()"]
    M -- "closed loop,<br/>speed" --> SB{{"brake<br/>set?"}}
    SB -- yes --> SB1["tacho.stop(),<br/>brake"]
    SB -- no --> SR["tacho.setSpeedRPM(setpoint),<br/>tacho.run()"]
```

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

```mermaid
stateDiagram-v2
    direction LR
    [*] --> OpenLoop
    OpenLoop --> Position: SET_MODE
    OpenLoop --> Speed: SET_MODE
    Position --> OpenLoop: SET_MODE
    Speed --> OpenLoop: SET_MODE
    Position --> Speed: SET_MODE
    Speed --> Position: SET_MODE
```

| Command | Refused with | When |
| --- | --- | --- |
| `SET_MODE` | `NOT_BUILT` | a closed mode for a motor whose port is not an encoder, or speed in a build without the speed loop |
| `SET_MODE` | `UNDEFINED_VALUE` | a mode value the contract does not define |
| `SET_OPEN_LOOP` | `WRONG_MODE` | a nonzero PWM for a motor in a closed mode; neither PWM is applied |
| any actuating command | `ESTOP`, `WATCHDOG_TRIP`, `FAULT` | while that hold is in force, in that order of precedence |

## Holds and faults

Three things stop both motors: a held e-stop, a command-watchdog trip and a
latched stall fault. Each brakes both motors, zeroes the PWM commands and
speed setpoints, and keeps the position setpoints on the encoders while the
shafts coast. Nothing resumes when a hold ends: the controller sends new
commands.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Running
    Running --> EStop: e-stop pressed
    EStop --> Running: released
    Running --> WatchdogTrip: armed watchdog,<br/>bus silent for<br/>the timeout
    WatchdogTrip --> Running: CLEAR_WATCHDOG_TRIP<br/>or serial WDCLEAR
    Running --> StallFault: a motor driven<br/>without moving
    StallFault --> Running: CLEAR_FAULTS<br/>or serial FAULTCLEAR
```

A stall is the library's: a motor driven for `DCMT_STALL_TIMEOUT_MS`
(1000 ms) without moving `DCMT_STALL_MIN_COUNTS` (4) encoder counts. The
library brakes that motor, and the firmware latches the fault and holds both.

## Builds

One PlatformIO environment per board generation, MCU and port wiring. Each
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

[Hardware Revisions](hardware-revisions.md) maps each generation to its
pins.
