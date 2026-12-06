# DC Motor Driver IC Carrier

DC Motor Driver IC Carrier Slice for BREAD: two brushed DC motor channels, each
an H-bridge of two Infineon IFX007T half-bridges with a fuse, current sense and
a fault flag, driven by an Arduino Nano, with two quadrature encoder inputs.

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
The board is 2 oz copper on 1.6 mm. The motor and supply paths are at least 2.5 mm
wide.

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

## Front edge, top to bottom

J7 motor (`M-`/`M+`), J6 supply (`-`/`+` under `PWR`), J3 encoder, J2 encoder,
J4 supply (`-`/`+` under `PWR`), J5 motor (`M-`/`M+`). The U3 channel uses J7/J6/J3, the
U2 channel J4/J5/J2. For which firmware motor each one is, see
[hardware revisions](docs/hardware-revisions.md).

## Documentation

Please refer to the [docs](/docs) for more info.

---

<div align="center">
  <p>
    <img src="https://img.shields.io/badge/Developed_by-UWO--FAST--et--al-orange" alt="Developed by UWO-FAST et al.">
    <img src="https://img.shields.io/badge/Powered_by-Open_Source-blue" alt="Powered by Open Source">
  </p>
</div>
