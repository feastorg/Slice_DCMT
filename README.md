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

**Set S1 and S2 with both supplies off, and only once `+` to `-` at J4 or J6
reads under 12 V with the switch on `EXT`.** C5 and C10 stay charged for a
minute or more. Moving a switch to `BUS` puts that charge on the Loaf's +12V: with C5 at
24 V the rail of every Slice jumps to more than 20 V.

**The Loaf must be off too.** Empty, C5 and C10 (680 µF each) do the opposite: moved to `BUS` on a live
Loaf they pull its +12V down, to about 4 V with both by my estimate, and every Slice on it can reset.

**J2 and J3 are for 5 V encoders only. Never put 12 V or 24 V on them.** They go
straight to the Nano's A0 to A3 and to the +5V rail, so a higher voltage reaches
the Nano and every logic chip. They sit next to J4 and J6: check each plug. Take
at most 100 mA from the two `5V` pins together.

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
inputs low, and firmware cannot override the gate. **The hardware does not
remember a stop:** when the line goes high again, a motor whose PWM line is still
high and whose BRAKE is low runs at once. Firmware must hold PWM low until a new
command comes. JP1 (`BENCH`) ties the line high for bench use; the silkscreen reads
`JP1 OPEN IN LOAF`.

What the motor does in a stop depends on BRAKE. With BRAKE low the driver shorts
the motor, which brakes it. With BRAKE high, or when +5V is lost or the Nano
resets, the motor coasts, and a held load drops. The stop does not remove the
motor supply: VS stays live. If U4 fails with its output high, neither the gate
nor D2 sees a stop, since both read that output. Where a moving load can hurt
someone, cut the motor supply as well.

## Status

- Built: G3 is not yet built. Its silkscreen title reads "G3 r1 11-2026".
- Assembly: snap the JLC panel's rails off and sand the edge before soldering the
  hand parts; a break-off tab sits partly in front of D1. The hand parts are A1, C5, C10, D1, F1, F2,
  J1-J7, S1, S2, U2, U3, U7 and U8. U2, U3, U7 and U8 (IFX007T) have a tab on a large copper area. Do not
  use a hot plate: the back carries parts. Preheat the whole board from below with hot air or infrared,
  well under solder's melting point, and solder the tab from above with hot air. Solder them before the
  through-hole parts.
- Tested: the [bench records](docs/bench/README.md) cover the firmware on
  G1 and G2 boards; none covers G3. Do the [first power-up](docs/testing.md) before you
  connect a motor to a G3 board.
- Known issues: G3 has no firmware profile yet
  ([#18](https://github.com/feastorg/Slice_DCMT/issues/18)), and `brake()`
  does not brake on G3 ([#141](https://github.com/feastorg/Slice_DCMT/issues/141)).
  The rest are in [open issues](https://github.com/feastorg/Slice_DCMT/issues).

## Use

Firmware: [`firmware/`](firmware/README.md) in this repo (PlatformIO),
with build environments for G1 and G2 boards. It has no G3 environment
yet (#18). **Do not load a `gen1` or `gen2` build onto a G3 board.** Its pins are other ones, and
its `brake()` lets a G3 motor coast. `firmware/g3-bench/` is a sketch for the
[first power-up](docs/testing.md) of a G3 board, one motor at a time up to 50 %. It is not
the G3 firmware, and it has not run on a board.

### USB and an unpowered Loaf

The 5 V buck starts at about 7.6 V on the bus (8.1 V at most) and stops at about 6.7 V (7.4 V at most), so it
stays off while only USB feeds the Slice. D22, a diode in front of the buck, keeps USB off the 12 V: on USB
alone this Slice puts only leakage on the bus, under 0.5 V across 1 kΩ. Still do not plug USB into a Slice in an
unpowered Loaf, and unplug it before you switch the Loaf off: other Slices may lack this diode, and then put
about 4 V there.

**If the 12 V fails while USB is in, the Nano goes on.** A motor on `EXT` keeps running from J4 or J6 as long
as the stop line is fed. If the controller that feeds the line goes off too, the motor stops, and runs again by
itself when the line comes back, if its PWM is still on. A motor on `BUS` loses its supply and coasts, and runs
again by itself when the 12 V returns, if its PWM is still on. Take USB out before you switch the 12 V on again.
A motor on `EXT` then coasts, and a held load drops. Pressing the stop is not enough: the hardware does not
remember it.

## Ratings (G3 r1)

| | Per channel | Condition |
|---|---|---|
| Continuous motor current, external supply (J4/J6, S1/S2 on `EXT`) | 3 A | no heatsink, ambient up to 35 °C |
| Continuous motor current from the backplane (S1/S2 on `BUS`) | 1.5 A | two motors take up to 3 A from the Loaf, half of the 6 A it supplies in all: add up the stack first, as the [Loaf's README](https://github.com/feastorg/Loaf_x004#power) shows, or use `EXT` |
| External supply voltage (VS) | 12-24 V nominal, up to 26.4 V | a battery that stays under 26.4 V, or a supply that can sink current: see [Slowing a motor down](#slowing-a-motor-down) |

**24 V is the nominal maximum, and nothing on the board enforces it.** S1 and S2
are rated 28 V DC and up to 65 °C (C&K 1000 series, 6 A), the fuses 32 V, the bulk capacitors
35 V and the IFX007T 40 V absolute maximum (p.6). The room above 24 V is needed
when a motor slows down, and when the IFX007T switches off a shorted motor lead:
I estimate a spike of 31-39 V at 24 V.

### Slowing a motor down

**To slow a motor down, set PWM 0 with BRAKE low. Do not lower the duty while it
is turning fast.** At a lower duty the half-bridges work as a boost converter:
the turning motor charges the bulk capacitor, and most supplies cannot take that
current. Once the motor has slowed, set the lower duty. Ramp the duty when you
raise it. A ramp down is safe only if it is slower than the motor would slow by
itself.

The brake current is the motor's voltage over its winding resistance, up to 24 A
for 1 Ω at 24 V. **Keep it under 50 A, the IFX007T's rating: use no motor under
0.6 Ω at 24 V,** measured cold, since a warm winding has more resistance. At
26.4 V that is 44 A. The current flows only through the motor and the drivers, so
the current sense reads 0 and the fuse does not protect it. Above about 9 A it can
pull THRM low while DIR is high. Firmware must not answer that with BRAKE high,
which lets the motor coast.

In a model with a supply that cannot sink current, 680 µF and an assumed motor of
1 Ω and 0.07 V·s/rad at 24 V, VS peaks at:

| From 90 % duty | No clamp | With D20 or D21, at most | Energy in the TVS |
|---|---|---|---|
| to 30 % in 2 ms, bare rotor | 49 V | 33 V | 0.8 J |
| to 30 % in 2 ms, 10 times the inertia | 66 V | 33 V | 9 J |
| to 30 % in 1 s, 10 times the inertia | 46 V | 32 V | 4-6 J |
| to 0 in 0.5 s, 10 times the inertia | 134 V | 33 V | 10 J |
| straight to 0 with BRAKE low, either | 24 V | 24 V | 0 |

The TVS diodes D20 (at C5) and D21 (at C10), SMCJ26A, stay off up to 28.9 V, so a
24 V supply at +10 % does not turn them on. They hold about 33 V, under the
capacitors' 35 V.

**What the TVS does not cover:**

- A motor with a heavy load. The part takes about 2 J in 1 ms and about 8 J in
  10 ms, where its datasheet curve ends. 9 J over 0.3 s is outside the curve: it
  can fail, most likely as a short, and the fuse then blows if the supply can
  deliver well over 5 A.
- Repeated braking by lowering the duty, even with a small motor. It is there for
  the occasional mistake.
- `BUS`. There the motor charges the Loaf's +12V, where C1 and other Slices'
  parts are rated 25 V, and D20 and D21 do not conduct below 28.9 V. The model
  gives 19-32 V. Use only small motors with little inertia on `BUS`.
- A supply above 26.4 V, or a wrong one. That includes a 24 V lead-acid battery
  while it is charged (about 28.8 V) and a full 7S lithium pack (29.4 V).

For a motor with inertia use one of these, and still slow it with PWM 0 and BRAKE
low: a battery that stays under 26.4 V (a 24 V lead-acid one off its charger, or a
6S lithium pack), a supply that can sink current, or an external brake chopper or
clamp.

### Reversing a motor

**Stop the motor before you change DIR: PWM 0 with BRAKE low, until it stands still.** If DIR changes
while it turns, the supply and the motor's own voltage add, and the current can reach twice the supply
voltage over the winding resistance. Unlike the brake current it comes from the supply. In a model at
24 V and 90 % duty, with 1 mH, 0.07 V·s/rad and 10 times the rotor's inertia, all assumed:

| Motor | Peak, motor and supply | Supply I²t in 100 ms |
|---|---|---|
| 0.6 Ω | 56 A, 5.6 ms of it over 50 A | 48 A²s |
| 1 Ω | 38 A | 30 A²s |
| 1 Ω on 12 V, as on `BUS` | 19 A | 8 A²s |

Expect a blown F1 or F2 on `EXT`. On `BUS` the Loaf's +12V dips, to about 10.5 V in the model, and other
Slices can reset. The 0.6 Ω limit above covers braking only: **if anything may reverse the motor while it
turns, use no motor under 1 Ω at 24 V, or 1.1 Ω at 26.4 V** (48 A at most).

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
3568 holders, one per motor supply. WXNV is the pack of 3000: for a few, buy the same
fuse as 0297005.L (50) or 0297005.H (100). These figures are from Littelfuse's MINI 32 V
data sheet (revised 2024-09-27):

- **They hold 3 A continuous.** The sheet allows a 5 A fuse 4.0 A at 40 °C and 3.7 A at
  60 °C.
- **They do not cut at 5 A.** At 6.75 A one may take 10 minutes to open, and 6 A is all
  that S1 and S2 are rated for. Set the supply's current limit, if it has one, to what
  the motor needs.
- **They break up to 1000 A at 32 V DC.** A 5 A fuse has 17.75 mΩ cold (typical), so at
  26.4 V only a battery with under about 9 mΩ, its leads included, can pass more through
  it. A large lead-acid or lithium battery on short leads can. It needs a fuse at its own
  terminal that breaks its full short-circuit current.

The blades are 7.5 mm long and the holder is 7.37 mm high, so their tips can touch the
board. On the top layer there is therefore no copper under the holders but that of the
blade above it. Keep it so in a new layout.

Under PWM the supply current is lower than the motor current, so a motor stalled
at part duty can draw more than 5 A without blowing the fuse.

J4 and J6 have this fuse but no reverse-polarity protection: a reversed supply
conducts through the drivers' body diodes and the bulk capacitor until the fuse
blows. Check the polarity first.

**Use an external supply whose negative is not joined to the Loaf's,** also not by a
laptop on USB. Joined, the bus ground carries motor current even with correct wiring: by
calculation 2.3 of 3 A with 1 m of AWG18 as minus lead, 1.3 A with 5 mΩ. Readings on other
Slices may then shift. If you must join them, keep that lead short and thick. Connect the
`-` of J4 and J6 first and remove it last, supply off: with it loose, the bus ground
carries all of it. Swapped wires short the supply through it, past F1 and F2, in either
position of S1 and S2. So fit a 5 A fuse in each `+` wire as well, at the supply.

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
