# DC Motor Driver IC Carrier (DCMT)

DCMT drives two brushed DC motors for actuation experiments. Each
channel is an H-bridge of two Infineon IFX007T half-bridges (U2 and U7
for motor 1, U3 and U8 for motor 2) with a fuse, current sense and a
fault flag, driven by an Arduino Nano, with a quadrature encoder input
per motor.

**Board:** S, 70 × 100 mm · **MCU:** Arduino Nano, socketed ·
**Generation:** G3 · details in [`slice.yaml`](slice.yaml)

**Site:** [docs, schematic, board renders, fab outputs and case](https://feastorg.github.io/hardware/Slice_DCMT/)

## Connections

All on the front edge, starting from the end opposite the status LED
(D1). The silkscreen marks each terminal.

| Ref | Label on the board | What it carries |
| --- | --- | --- |
| J7 | `M-`, `M+` | Motor 2: pin 2 `M-` (OUTPUT1), pin 1 `M+` (OUTPUT2) |
| J6 | `PWR`: `-`, `+` | Motor 2 external supply: pin 2 `-` (GNDPWR), **pin 1 `+`** |
| J3 | `A`, `B`, `5V`, `0V` | Encoder 2: pin 4 A, pin 3 B, pin 2 +5V out, pin 1 GND |
| J2 | `A`, `B`, `5V`, `0V` | Encoder 1: pin 4 A, pin 3 B, pin 2 +5V out, pin 1 GND |
| J4 | `PWR`: `-`, `+` | Motor 1 external supply: pin 2 `-` (GNDPWR), **pin 1 `+`** |
| J5 | `M-`, `M+` | Motor 1: pin 2 `M-` (OUTPUT1), pin 1 `M+` (OUTPUT2) |

On J4 and J6 the `+` terminal, pin 1, is the one toward the status LED's
end. Each supply terminal feeds its motor only with its slide
switch (S1 for motor 1, S2 for motor 2) on `EXT`; on `BUS` the motor runs
from the bus +12V. Each motor supply passes its fuse, F1 or F2. For which
firmware motor each channel is on each board generation, see
[hardware revisions](docs/hardware-revisions.md).

## Nano pin map

G3 (r1, 11-2026). G1 and G2 use other pins; see
[hardware revisions](docs/hardware-revisions.md).

| Pin | Net | Purpose |
| --- | --- | --- |
| D2 | ESTOP_SNS | E-stop input, LOW = stop: reads the gated e-stop through R12 (1k) |
| D3 | INT | slot bus INT |
| D4 | SYNC | slot bus SYNC |
| D5 | LED | status LED D1 (WS2812B-4020) |
| D6 | THRM2 | motor 2 fault flag |
| D7 | DIR2 | motor 2 direction |
| D8 | BR2 | motor 2 brake |
| D9 | PWM2 | motor 2 PWM, through the e-stop gate U5 |
| D10 | PWM1 | motor 1 PWM, through the e-stop gate U5 |
| D11 | DIR1 | motor 1 direction |
| D12 | BR1 | motor 1 brake |
| D13 | THRM1_B | motor 1 fault flag, buffered by U6 through R27 (430 Ω), because the boot loader drives D13 at every reset. The Nano's D13 LED needs its own series resistor (1k on the usual boards): with a bare LED, D13 cannot read high and shows a false motor 1 fault |
| A0 / A1 | B1 / A1 | encoder 1 (J2) |
| A2 / A3 | B2 / A2 | encoder 2 (J3) |
| A4 / A5 | I2C_DAT / I2C_CLK | slot bus I2C |
| A6 | CSENS2 | motor 2 current sense |
| A7 | CSENS1 | motor 1 current sense |

**E-stop.** Bus pin 6 reaches U4 (SN74LVC1G17) through R9 (1k), with
R10 (100k) to GND. U4's output, ESTOP_OK, gates both PWM lines in U5
(SN74LVC2G08): an open, low or unwired line holds both drivers' PWM
inputs low, and firmware cannot override the gate. JP1 (`BENCH`) ties
the line high for bench use; the silkscreen reads `JP1 OPEN IN LOAF`.

## Status

- Built: G3 is not yet built. Its silkscreen title reads "G3 r1 11-2026".
- Assembly: snap the JLC panel's rails off and sand the edge before soldering the
  hand parts; a break-off tab sits partly in front of D1.
- Tested: the [bench records](docs/bench/README.md) cover the firmware on
  G1 and G2 boards; none covers G3.
- Known issues: G3 has no firmware profile yet
  ([#18](https://github.com/feastorg/Slice_DCMT/issues/18)), and `brake()`
  does not brake on G3 ([#141](https://github.com/feastorg/Slice_DCMT/issues/141)).
  The rest are in [open issues](https://github.com/feastorg/Slice_DCMT/issues).

## Use

Firmware: [`firmware/`](firmware/README.md) in this repo (PlatformIO),
with build environments for G1 and G2 boards. It has no G3 environment
yet (#18).

### USB and an unpowered Loaf

With the Loaf unpowered, do not plug USB into the Nano. Its 5 V reaches the +5V rail and, through
the upper switch in U1 (AP63205), the bus +12V at about 4 V. The USB port then feeds every Slice on
the Loaf. Power the Loaf first, or take this Slice off it.

## Ratings (G3 r1)

| | Per channel | Condition |
|---|---|---|
| Continuous motor current, external supply (J4/J6, S1/S2 on `EXT`) | 3 A | no heatsink, ambient up to 35 °C |
| Continuous motor current from the backplane (S1/S2 on `BUS`) | 1.5 A | the slot current is not defined in the slice interface; Loaf_x004's jack is 8 A for the whole loaf |
| External supply voltage (VS) | 12-28 V | 28 V is the S1/S2 rating (C&K 1000 series, 6 A at 28 V DC) |

Nothing on the board enforces the 28 V limit. The IFX007T runs to 40 V, but the
bulk capacitors are rated 35 V and the fuses 32 V.

## Motor driver

The IFX007T (datasheet Rev. 1.0) is an integrated half-bridge for 8-40 V. At 3 A
a motor's pair loses about 0.45 W, so it needs no heatsink. It replaces the
LMD18200, which loses up to 11.5 W at 3 A and cannot be cooled inside the case.
The board is 1 oz copper (35 µm) on 1.6 mm. The motor and external supply paths
are at least 2.3 mm wide (VS at the IFX007T pins); the backplane +12 V feed
narrows to 1.4 mm, for its 1.5 A. The worst motor path is the VS branch to each
IFX007T, 2.55 mm of copper at its narrowest cut: it rises 5.9 K at 3.75 A (the
5 A fuse at 75 %) and 3.6 K at the 3 A rating, by IPC-2221 for external layers.

- **What could replace it:** the BTN8982TA and BTN8962TA have the same pins and
  footprint. They are specified for 8-18 V, so use them on 12 V supplies only.
- **It has no useful current limit.** It limits at 55-98 A (p.15). F1 and F2
  protect the wiring and tracks instead.
- **Faults:** the thermal flag (THRM1, THRM2) goes low on over-temperature or
  over-current. A motor start above about 9 A can trip it briefly.
  Over-temperature latches off until BRAKE goes high for 4 µs.

| PWM | DIR | BRAKE | Motor |
|---|---|---|---|
| 1 | 1 | 0 | `M-` high, `M+` low |
| 1 | 0 | 0 | `M-` low, `M+` high |
| 0 | any | 0 | brake |
| any | any | 1 | off |

`M-` is the upper terminal and `M+` the lower one, as on G2, so a motor wired by
the marks turns the same way as on G2.

The motors are off from reset, because BRAKE is pulled high. E-stop holds PWM
low, so the motors are not driven.

**Firmware:** `brake()` in the LMD18200 library sets BRAKE high and PWM full on.
On G3 that lets the motor coast. It must set BRAKE low and PWM 0, which brakes
G1, G2 and G3.

## Fuses

F1 and F2 are 5 A, 32 V mini blade fuses (Littelfuse 0297005.WXNV) in Keystone
3568 holders, one per motor supply. They hold 3 A continuous.

Under PWM the supply current is lower than the motor current, so a motor stalled
at part duty can draw more than 5 A without blowing the fuse.

J4 and J6 have this fuse but no reverse-polarity protection: a reversed supply
conducts through the drivers' body diodes and the bulk capacitor until the fuse
blows. Check the polarity first.

**F1 and F2 do not help if the external supply shares its negative with the
Loaf's supply or a laptop.** Swapped wires at J4 or J6 then short that supply
through the bus ground, with S1 and S2 in either position. Fit a 5 A fuse in each
terminal's + wire as well, at the supply.

Connect the `-` of J4 and J6 first and remove it last, with the supply off. With
`-` loose and the negatives joined, the motor current returns through the bus
ground.

## Bulk capacitors

Each channel's bulk capacitor (C5 at U2, C10 at U3) is a 680 µF 35 V low-ESR
electrolytic, Panasonic EEUFC1V681S: 16 × 15 mm, so at most 16.5 mm tall under
the case's 21.6 mm above the board. Its ripple rating is 1.69 A rms at 100 kHz
and 105 °C (Panasonic FC-A catalogue, 1 Sep 2025, p.7); the worst case is about
1.5 A rms, at 3 A and 50 % duty. The frequency factor sets the margin (p.1):

| PWM | Factor | Rated ripple | Against 1.5 A |
|---|---|---|---|
| Nano, Timer1, 490 Hz | about 0.85 (between 0.75 at 120 Hz and 0.90 at 1 kHz) | 1.44 A | 4 % short |
| Nano Every, TCA0, 977 Hz | about 0.90 | 1.52 A | 1 % over |

So on a Nano at 3 A and 50 % duty the capacitor runs slightly past its rated
ripple. The rating holds at 105 °C, and the catalogue gives no figure for lower
temperatures; in a 35 °C lab the can runs well below 105 °C, so the expected
cost is shorter life rather than failure, but no datasheet figure backs that.
Below about 2.9 A, or away from 50 % duty, the ripple falls under 1.44 A.

## Current sense

A 10 mΩ shunt in each motor's supply and an INA240A2 (50 V/V) give 0.5 V/A at
A6 and A7: 1.5 V at 3 A and 2.5 V at the fuse's 5 A. One ADC count (4.88 mV) is
9.8 mA. The reading is the average supply current, about motor current × PWM
duty, so firmware must scale by duty. The INA282 has the same pins and gain.

---

<div align="center">
  <p>
    <img src="https://img.shields.io/badge/Developed_by-UWO--FAST--et--al-orange" alt="Developed by UWO-FAST et al.">
    <img src="https://img.shields.io/badge/Powered_by-Open_Source-blue" alt="Powered by Open Source">
  </p>
</div>
