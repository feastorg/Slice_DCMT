---
title: "Architecture Overview"
description: "High-level architecture: electrical, firmware, and mechanical design notes."
---

Overview of the electrical, firmware, and mechanical design of this Slice.
Generation-specific detail (pin maps, reworks, connector order) is in
[Hardware Revisions](hardware-revisions.md); firmware behaviour (modes,
refusals, watchdog, e-stop, faults) is drawn in [Firmware](firmware/index.md),
and the serial commands are in the
[firmware README](https://github.com/feastorg/Slice_DCMT/blob/main/firmware/README.md).

## 🧠 Purpose

This Slice drives two brushed DC motors, each through an H-bridge (an LMD18200
on G1 and G2, two IFX007T half-bridges on G3), under commands from the BREAD
controller over CRUMBS I2C. Each motor runs its own control mode: open
loop (signed PWM) or, with a quadrature encoder fitted, closed-loop
position or speed. A hardware e-stop, a command watchdog and latched stall
faults each brake both motors.

## 🔌 Interfaces

| Interface | Connector | Signals | Notes |
| --- | --- | --- | --- |
| Backplane | J1, 10-pin | 1 GND, 2 +12V, 3 I2C clock, 4 I2C data, 5 GND, 6 E-STOP, 7 INT, 8 SYNC, 9 +12V, 10 GND | Same pin order on G1, G2 and G3. On G3 the ground pins are driver ground (`GNDPWR`), joined to logic ground at NT1. E-STOP reaches D2, INT reaches D3; the firmware uses neither INT nor SYNC. |
| Motor outputs | one 2-terminal output per motor | H-bridge outputs | The driver numbering on the board does not always match the firmware's motor numbering, and G2 marks motor polarity opposite to G1; see Hardware Revisions. |
| Motor supply | per motor, a supply selection and supply terminals | backplane +12V, or a separate supply | G2 and G3: a switch per motor (SW1/SW2, S1/S2) chooses between them. G1: a 3-pin header per motor (J4/J5); see Hardware Revisions before fitting a shunt. G2's `+`/`-` silkscreen on these terminals is reversed. |
| Encoder headers | two 4-terminal headers, one per motor | A, B, +5V, GND | Order and MCU pins differ by generation; see Hardware Revisions. Unprotected MCU pins. |
| 5 V I2C | J18, G2 only: JST-SH, Qwiic form factor | GND, +5V, I2C data, I2C clock | The backplane I2C bus, brought out at 5 V. Qwiic parts are usually 3.3 V. G1 and G3 have none. |
| Status LED | WS2812B on D5, G2 and G3 | — | G1 has no LED. |

## 🪛 MCU Pin Mapping

The MCU is an Arduino Nano (ATmega328P) or Nano Every (ATmega4809) module;
both are used on G1 and G2.

| MCU pin | Function |
| --- | --- |
| D2 | E-stop input: the bus line itself on G1 and G2 (internal pull-up); on G3 r1 the buffered line through 1k, and a hardware gate also holds both PWMs low |
| D5 | Status LED (G2, G3); motor DIRECTION on G1 |
| D6, D9, D10 | Motor PWM: motor 1 on D6 and motor 2 on D10 on G1 and G2 (after the G2 reworks); motor 1 on D9 and motor 2 on D10 on G3 r1 |
| D6–D9, D11–D13 | Direction, brake and thermal flag; assignment differs by generation |
| A0–A3 | Encoder channels: motor 1 on A2/A3, motor 2 on A0/A1 |
| A4, A5 | I2C data, clock |
| A6, A7 | Driver current sense, by firmware motor: G1 A6 = motor 2 (U1), A7 = motor 1 (U2); G2 A6 = motor 1 (U1), A7 = motor 2 (U3); G3 r1 A6 = motor 1 (U3), A7 = motor 2 (U2). Passed to the driver library, never read by the firmware (#67) |

The full per-generation table is in Hardware Revisions, and the firmware's map
is `firmware/include/config_hardware.h`.

## 🔋 Power Domains

- Logic power (5 V): on G1, the Nano's own regulator, fed +12V on VIN. On G2
  and G3, an AP63205 buck converter from +12V; the Nano's VIN is unconnected.
  On G3 a diode (D22) in front of it keeps USB power off +12V.
  The encoder headers, the status LED and the Qwiic connector take this rail.
- High-current domain: each motor's driver is fed from that motor's selector,
  either backplane +12V or a separate supply input, on G3 through a 5 A
  fuse. G1 and G2 share one ground between logic and drivers. G3 separates
  driver ground (`GNDPWR`) and joins it to logic ground at one net tie (NT1).

### Grounding on G3

Checked on the G3 r1 board file on 2026-12-23
([#33](https://github.com/feastorg/Slice_DCMT/issues/33)). These are calculated
figures for 1 oz copper at 40 °C, not bench readings.

- **Motor return, 3 A per channel from J4 or J6:** the narrowest `GNDPWR`
  copper is 5.4 mm for motor 1 and 4.7 mm for motor 2, a rise of about 1 °C
  (IPC-2221). Each driver's GND pin has five 0.8/0.4 mm vias to B.Cu. The drop
  from a GND pin to its terminal is at most 4.7 mV.
- **Motor return from the backplane, 1.5 A per channel:** 6.3 mm, under 1 °C, at
  most 8 mV from a GND pin to J1.
- **NT1** is the only join between `GND` and `GNDPWR`, and no motor current goes
  through it. Logic ground and a driver's GND pin differ by at most 3.9 mV on
  J4/J6 power and 8 mV on backplane power.
- **Current sense:** each INA240 input has its own track from the inner edge of
  its shunt pad, and its reference pins are on `GND`. The 16 Hz filters
  (10k, 1u) sit at the Nano's A6 and A7 and return to `GND`.
- **Driver decoupling:** a 1 µF capacitor sits under each driver, 0.1 mm from
  the VS pin and 5.6 mm from the GND pin. The 680 µF capacitors are 18 and 30 mm
  from motor 1's VS pins.
- **Signals over the split:** 19 nets run over both grounds. The longest runs
  over `GNDPWR` are motor 2's INH (49 mm of 81), DIR2 (47 of 96) and THRM2 (45 of
  99). They are slow or static, so I left them.
- **Encoder ground:** J2 and J3 share one 0.2 mm track, 60 mm long and about
  0.16 Ω, so 50 mA of encoder current shifts it by 8 mV.

Not checked: the ground shift during a switching edge. Measure it on the first
board, `GND` to `GNDPWR` at a driver, with both motors running.

## 🧱 Firmware

PlatformIO, Arduino framework. [Firmware](firmware/index.md) draws the
structure, the loop, the modes and the holds, and lists every build. The
base builds are `gen1_nano`, `gen2_nano`, `gen1_nanoevery` and
`gen2_nanoevery`; G3 has no build yet.

- `setup()` enables the e-stop input, starts CRUMBS on the I2C address and
  registers the command handlers, starts both drivers at zero output, then
  samples the e-stop for one second before enabling the 1 s AVR watchdog.
- `loop()` runs, in order: AVR watchdog reset, e-stop, status LED, command
  watchdog, motor control, stall-fault check, one serial command line, debug
  output.
- CRUMBS handlers run in the I2C interrupt and write the shared command state.
  The control loop copies that state in short interrupt-masked windows and acts
  on the copy, so a handler never drives a motor directly.
- Wire format: `bread-crumbs-contracts` (`dcmt_ops.h`). Libraries: CRUMBS,
  LMD18200, DCMotorServo (position servo and speed loop, with PID_v1), Encoder,
  and bread-slice-core (e-stop, command watchdog, status LED).

## 🧩 Mechanical

- Mounting pattern: `slice-standard-v0` (`slice.yaml`): four holes, 5 mm in
  from each corner, at the same positions on G1, G2 and G3. G1's are drilled
  3.2 mm; G2's and G3's are drilled 5 mm.
- Dimensions: 70 mm × 100 mm board outline, the same on G1, G2 and G3.
- Notes: the backplane connector J1 is on one long edge; the motor, supply and
  encoder terminals are on the opposite edge.
