# DC Motor Driver IC Carrier

DC Motor Driver IC Carrier Slice for BREAD: two brushed DC motor channels, each
an LMD18200 H-bridge with current sense and a thermal flag, driven by an Arduino
Nano, with two quadrature encoder inputs.

## Ratings (G3 r1)

| | Per channel | Condition |
|---|---|---|
| Continuous motor current, external supply (J4/J6, S1/S2 on `EXT`) | 3 A | the LMD18200's continuous rating (TI SNVS091F p.1, p.3), with a bolt-on heatsink of 6.7 °C/W or better (below), ambient up to 35 °C |
| Continuous motor current from the backplane (S1/S2 on `BUS`) | 1.5 A | the slot current is not defined in the slice interface; Loaf_x004's jack is 8 A for the whole loaf |
| External supply voltage (VS) | 12-28 V | 12 V minimum for VS operation (SNVS091F p.3); 28 V is the slide-switch limit, which is not yet confirmed from a C&K datasheet |

The 28 V limit comes from S1/S2's rating alone: nothing on the board enforces
it. The LMD18200 runs to 55 V (SNVS091F p.3), but the bulk capacitors are
rated 35 V, so an external supply above 28 V is outside this board's rating.

The board is 2 oz copper on 1.6 mm. Motor and supply paths are sized for 3 A
per channel and 6 A on the shared +12V run (IPC-2221, external layer, 10 °C
rise: 0.67 mm and 1.75 mm at 2 oz). Each VS pour runs to its driver's pin 6:
about 303 mm² of F.Cu for U2 and 195 mm² for U3, short of the 1 in² (645
mm²) SNVS091F p.11 suggests, because B.Cu is the continuous GNDPWR plane.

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
Below about 2.9 A, or away from 50 % duty, the ripple falls under 1.44 A. 680
µF is above the LMD18200's 100 µF per amp (SNVS091F p.10).

## Heatsinks and the case

Each driver stands upright at one A end of the board with its tab (pin 7, GND)
facing out through a window in the case end wall, so any off-the-shelf bolt-on
TO-220 heatsink fits it: bolt it to the tab outside the case with thermal
compound and no insulator.

| | +A end (U3) | −A end (U2) |
|---|---|---|
| Tab back face | A +52.3 (the outer face of the end wall) | A −52.3 |
| Tab across E | E 40.4-60.6, centre E 50.5 | E 46.3-66.5, centre E 56.4 |
| Tab screw hole (Ø3.81) | E 50.5, about 17.8 mm above the board top (N +16.5) | E 56.4, N +16.5 |
| Clear of | | the Nano USB port, E 30-43 |

The tab top is about 20.6 mm above the board (N +19.3), 1 mm under the roof.
A heatsink must stay inside the slice's 29.6 mm N band. The end-wall windows,
and keeping the ear screws (slot interface `retention.driver_access`) reachable
with a heatsink fitted, are a follow-up in bread-mechanical.

### Rating

At 3 A two switches conduct. Their on-resistance is 0.33 Ω typical at 25 °C
and 0.6 Ω maximum over temperature (SNVS091F p.3), so each driver loses about
8.4 W typically when hot and 11.1 W at the worst-case limit, including the
supply current. With θJC 1.0 °C/W (p.3), 0.4 °C/W of compound, a 35 °C lab
and the 125 °C operating junction limit (p.3):

| Loss | Heatsink needed |
|---|---|
| 8.4 W (typical, hot) | 9.3 °C/W or better |
| 11.1 W (worst case) | 6.7 °C/W or better |

A common off-the-shelf bolt-on TO-220 heatsink in the 5-7 °C/W class covers
the worst case. Check its datasheet figure at about 10 W, natural convection,
and that it fits the envelope above.

The drivers protect themselves: the thermal flag (THRM1, THRM2) goes low at
145 °C and the output shuts down at 170 °C (SNVS091F p.4).

## Current sense

R1/R2 are 3.65 kΩ, so 3 A at the maximum 450 µA/A sensitivity stays at 5 V
(SNVS091F p.3, p.10). With 300-450 µA/A over temperature, one amp reads 1.10-1.64 V,
224-336 counts on the Nano's 10-bit ADC at 5 V (about 282 counts at the typical
377 µA/A). A 10 kΩ series resistor sits at A6 and A7. The output only sources
while the bridge drives, so the filtered reading is about current × PWM duty
(SNVS091F p.10); firmware must scale by duty.

## Front edge, top to bottom

J7 motor (`M+`/`M-`), J6 supply (`-`/`+` under `PWR`), J3 encoder, J2 encoder,
J4 supply (`-`/`+` under `PWR`), J5 motor (`M+` above the block, `M-` below). The U3 channel uses J7/J6/J3, the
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
