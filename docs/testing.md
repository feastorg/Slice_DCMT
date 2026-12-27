---
title: "Testing"
description: "First power-up of a G3 board, host tests and bench records."
---

# Testing

These steps are for a **G3** board. None is built, so nothing has been measured on one. If a step fails,
switch off, do what it says, and repeat it before you go on. For G1 and G2 see the [bench
records](bench/README.md); their pins and their e-stop jumper on D2 are not G3's (step 11).

- **No firmware in `firmware/` itself fits G3 yet** ([#18](https://github.com/feastorg/Slice_DCMT/issues/18)).
  Do not load a `gen1` or `gen2` build: [its pins are other
  ones](hardware-revisions.md#g3-has-no-firmware-profile). Steps 1 to 10 need no sketch. Steps 11 to 16 use
  the bench sketch in `firmware/g3-bench/`, which is only for a G3 board and only for this page.
- **You need** two bench supplies, 12 V and 5 A, with current limits and output switches: **A** for the bus
  side, **B** for J4 or J6. Their minus terminals must not be joined: with both off and nothing connected,
  minus to minus reads open. A meter; an oscilloscope; a thermometer; a Nano with an empty sketch (nothing
  in `setup()` and `loop()`); jumper wires with pins and two breadboard strips; 1 kΩ on two clip leads with
  a switch, the **stop lead**; four 8.2 Ω, 50 W, on a metal plate, as for the Loaf; 47 Ω, 5 W or more, to
  empty the capacitors; a 5 A fuse in B's plus lead; a clamp; and a small brushed 12 V motor, 1 Ω or more,
  under 1 A unloaded. Step 16 needs a Loaf with its e-stop chain, which takes its own 5 V: a Pi, or a third
  output at 5.0 V, limit 20 mA.
- **What can hurt:** when the stop is **released**, the motor runs again at once if its PWM line is still
  high and its BRAKE is low. The hardware does not remember a stop. **With USB in, a motor on `BUS` also runs
  again by itself when the 12 V returns.** Clamp the motor, put nothing on its shaft, and keep hands, hair
  and sleeves away. Nothing protects the motor supplies against reversed polarity, at J4, J6 or, on `BUS`,
  J1: C5 and C10 can then burst. A reversed J1 is not safe on `EXT` either: U1's enable pin has no
  protection. Take rings and watches off, and wear safety glasses. The resistors get hot.
- **USB alone keeps a motor on J4 or J6 running,** as it feeds +5V. With a switch on `BUS` the motor
  coasts when A goes off, but the sketch goes on. So switching A off is no stop, and USB is never the only
  supply.
- **"Switch on"** means: the stop lead open, B, then A, then USB. **"Switch off"** means: open the stop
  lead, B off, USB out, A off. Then clip the 47 Ω across B's two wires at the supply's end until J4 or J6
  reads under 1 V: C5 and C10 stay charged for a minute or more. Take it off again.
- **If something smokes, gets hot, or a motor does not stop: B first, at its output switch, then A, then USB
  at once.** With a switch on `BUS`: A first, then USB at once.
- **Move S1 and S2 only with everything off** and C5 and C10 under 1 V, as the
  [README](../README.md#connections) says.
- **Where to clip.** "+5V" and GND are J2's `5V` and `0V`. They sit side by side: with everything off, screw
  a short wire into each, and clip only to the wires' far ends. Keep those ends apart, so that they cannot
  touch. The motor supplies' minus is `-` at J4 and J6. Oscilloscope ground only on one of these. The motor
  nearer the LED's end is "MOT 1" (J5, supply J4, S1, F1), the other "MOT 2" (J7, J6, S2, F2). With a fuse
  in, its inner and outer contact are the two test points on its top, inner toward J1.

## Before power

1. **Look.** Lay the board on something that does not conduct. The Nano is out, F1 and F2 are out, S1 and S2
   on `EXT`.
   - C5 and C10: the long lead is in the square pad. C5's minus stripe points toward the terminals, C10's
     toward J1. Turned round, one can burst.
   - U2, U3, U7 and U8: no bridges between the seven leads, and solder under the whole tab.
   - JP1, at "JP1 OPEN IN LOAF", is open and stays open.
2. **Measure,** meter on ohms. A climbing reading can take a minute.

   | Red lead | Black lead | Good | If not |
   | --- | --- | --- | --- |
   | J1 pin 2 (12V) | J1 pin 1 (GND) | climbs above 10 kΩ | near 0: a short at J1, S1 or S2. Under 10 kΩ, but not near 0: a short behind D22, see the next row |
   | the banded end of D22 (back) | J1 pin 1 (GND) | climbs above 10 kΩ | near 0: a short near U1 or C1 |
   | J2 `5V` | J2 `0V` | climbs above 1 kΩ | near 0: a short near U1 or D1 |
   | U1 pin 1 (back, at `*`), on the pin itself | J2 `5V` | under 1 Ω | open: solder it. Without it +5V follows the 12 V and destroys the logic and the Nano |
   | F1's inner contact, then F2's | `-` at J4 | climbs above 1 kΩ | near 0: C5, C10, D20, D21 or a driver is shorted or turned round |
   | `M-` and `M+`, each | F1's (MOT 1) or F2's (MOT 2) inner contact, then `-` at J4 | not near 0 | U2 or U7 (MOT 1), U3 or U8 (MOT 2) is shorted |

   The switches, on both channels: on `EXT`, F1's outer contact reads under 1 Ω to J4 `+` and open to pin 2
   of J1. On `BUS` it is the other way round. If they are swapped, the switch is not what the label says:
   stop, and do not use the board. Back to `EXT`, and fit F1 and F2, 5 A.

   Then measure J4 `+` to `-`, and J6 `+` to `-`: each climbs above 1 kΩ. Near 0: take that fuse out, and
   look under its holder. Open: the fuse is blown or not seated.

## First power

3. **The bus side.** J4 to J7 empty. A: minus to J1 pin 1 ("GND", the end toward the board's title), plus to
   J1 pin 2 ("12V"), **limit 0.1 A**. Check the polarity at the wire ends with the meter first. Pin 3,
   beside the plus, is the bus clock: 12 V must not touch it. Set 6 V and switch A on: +5V stays near 0 V.
   Raise it slowly to 12 V: +5V comes at 7.2 to 8.1 V and reads 4.9 to 5.1 V, and under 0.05 A flows. Lower
   it: +5V goes at 6.0 to 7.4 V.
   - +5V above 5.2 V: A off at once, then check U1's pin 1. A at its limit: back to step 2.
   - +5V missing, or at other voltages: check D22 (its band points to the regulator), R28, R29, U1 and
     L1.
4. **The motor supplies.** Switch off. B: minus to J4 `-` first, then plus to `+`, 12 V, **limit 0.1 A**,
   polarity checked at the wire ends. B on, then A: B charges C5 within a second, then shows under 0.02 A,
   and F1's inner contact reads 12 V. Switch off, and the same at J6, C10 and F2. If B stays at its limit: B
   off, back to step 2.

## Functions without a sketch

Wires in the Nano's socket do here what the Nano will do later. One strip is +5V, from the socket's 5V hole
(the terminals' side, 4th from the end away from "USB"), the other GND, from the 2nd hole there. Never join
the two.

5. **The hardware stop, and one direction.** Switch off. B on J4, limit 0.6 A. The four resistors in series,
   32.8 Ω, from MOT 1's `M+` to `M-`. Wires from the socket's holes on J1's side: D10 (13th, PWM) to +5V,
   D11 (14th, direction) to GND, D12 (15th, brake) to GND. The stop lead, **open**, from the +5V strip to J1
   pin 6 ("ESTOP").
   - Switch on. `M+` to `M-` reads **0 V**. Close the stop lead: +11.6 to 12.1 V, B shows 0.34 to 0.40 A,
     and the socket's hole A7 (the terminals' side, 5th) reads 0.16 to 0.21 V: the current sense. D13 (15th
     there) reads about 5 V: no fault. Open the lead: 0 V at once.
   - Close it again: **the 12 V comes back by itself.** Only a sketch can remember a stop, and until it
     does, connect no motor.
   - Voltage with the lead open: the stop does not work. Check U4 and U5, go no further. 0 V with it closed:
     J1 pin 6 should read about 4.9 V; then check the wires, U9, U11, U2 and U7.
6. **The other direction, brake and off.** Switch off, D11 to +5V. Switch on, stop lead closed: -11.6 to
   -12.1 V.
   - Open the stop lead: `M+` to `M-` reads 0 V, and **each of them reads about 12 V against J4 `-`**. That
     is the brake, and it proves that the drivers are awake while the stop holds.
   - Switch off, D12's wire to +5V, switch on, stop lead closed: under 0.1 V across the resistors, and B
     under 0.02 A. That is "off": a motor would coast.
7. **MOT 2 the same,** steps 5 and 6: switch off, the resistors to J7, B to J6. D9 (12th) is its PWM, D7
   (10th) direction, D8 (11th) brake, A6 (6th on the terminals' side) current sense, and D6 (9th on J1's
   side) its fault line. Then check U3, U8, U10 and U12 where step 5 names others.
8. **`BUS`.** Switch off, B's wires off J6, everything under 1 V. S1 to `BUS`, the resistors to J5, the
   wires as in step 5. A's limit 0.6 A. Switch on, close the stop lead: the same voltage as in step 5, now
   from A, and J4 `+` reads 0 V. Switch off; here the 47 Ω goes across A's wires, until F1's inner contact
   reads under 1 V. S1 back to `EXT`. The same with S2 on MOT 2. Then switch off, both on `EXT`, and take
   the wires out of the socket, and the stop lead and the resistors off. **A's wires and J2's two stay.**

## USB and 12 V together

9. All wires are out of the socket, and B's are off. Fit the Nano with the empty sketch, its USB socket
   toward the LED's end. A off, USB in: +5V reads 4.3 to 4.9 V (calculated). If it is outside 4 to 5.3 V: USB
   out, back to step 2.
   - **USB stays off the bus.** USB out, S1 and S2 to `BUS`, both of A's wires off at the supply, still in
     J1. Clip the stop lead, closed, between their free ends. USB in, at room temperature: after 10 s the
     1 kΩ reads under 0.5 V, and +5V as before. Without the 1 kΩ more than 0.5 V is no fault: it is leakage.
   - In between: D22 is warm or leaks too much. Let it cool, and measure again.
   - About 4 V: USB out, wait 10 s with the 1 kΩ still on, both switches to `EXT`, USB in, and measure
     again. Still about 4 V: D22 is shorted or bridged. Under 0.5 V now: U2, U3, U7, U8, U13 or U14 passes
     USB power on. Repair it before the board goes into a Loaf.
   - USB out, both switches back to `EXT`, the stop lead off, A's wires back on the supply, polarity
     checked, limit 0.5 A. USB in. Step 10 then shows that the wires still have contact in J1.
10. Oscilloscope on +5V, single shot, trigger at 5.3 V. Switch A on with USB in: the peak stays under 5.5 V,
    and +5V then reads 4.9 to 5.1 V. This once: normally the 12 V comes first. Switch A off, wait 10 s, and
    repeat with the trigger halfway between the two readings of +5V: it must fire, or the first result
    proves nothing. Above 5.5 V: check R28 and R29, and until then never have USB and 12 V on together.

## Functions with a sketch

The sketch in [`firmware/g3-bench/`](../firmware/g3-bench/) is a PlatformIO project of its own, for the bench
only. It has not run on a board yet. From the repo's root, `pio run -d firmware/g3-bench -t upload` builds it and
loads it. Then `pio device monitor -d firmware/g3-bench` shows what it prints, at 115200 baud, and sends each
character you type. Opening the monitor usually resets the Nano: both motors are then off.

**Closing the monitor does not stop a motor: type `x` first. The sketch cannot see the 12 V either:** with USB in, a
motor on `BUS` coasts when the 12 V goes, and runs again by itself when it returns. Type `x`, or take USB out,
before you switch the 12 V on again.

| Type | What it does |
| --- | --- |
| `1`, `2` | the next keys mean MOT 1 or MOT 2. Only while none is driven, so never both at once. After a reset it is MOT 1 |
| `f`, `r` | forward (`M+` is plus) or reverse, at 0 %: it brakes for 2 s, and until then the line says `wait`. Does nothing while a motor is driven. If the motor still turns after the 2 s, wait until it stands: the ramp would pump its supply up |
| `q`, `h` | ramps up to a quarter or half, 25 or 50 %. Does nothing before the 2 s are over, and never lowers the duty |
| `x`, `0` | stop: PWM 0 with BRAKE LOW, at any time. A motor that was on brakes |
| `HANG` | hangs the sketch, to test the watchdog |

The keys are not those of Slice_GDHB's sketch: there `2` is a duty, and `0` ramps down.

Every second, and after each command, it prints one line, here for MOT 1 at 25 % in reverse:

```text
D2=1 A0=1 A1=1 A2=1 A3=1 A6=0 A7=9 D6=1 D13=1 D10=25% D11=1 D12=0 MOT1=-25%
```

A7 is MOT 1's current sense and A6 MOT 2's, as counts from 0 to 1023 of the +5V. The last item is `off` (it would
coast), `brake`, `wait` or the duty. `STOP` comes behind it in a stop, and `FAULT` after a fault, until the next `f`
or `r`. While D6 or D13 shows 0 those do nothing: press the Nano's reset button. D13=0 from the start, with all else
right, can also be the Nano: see [D13](../README.md#nano-pin-map). The LED is blue for the first second, then red in
a stop, amber after a fault, else green. Red wins over amber.

On the desk, with the Nano alone, any values are right: only the line has to come. In the board on USB alone,
without the stop lead and with J2 and J3 empty, it shows D2=0, A0 to A3, D6 and D13 all 1, A6 and A7 near 0, and
`MOT1=off STOP`; red is right.

11. **The sketch does this,** and nothing goes on J5 or J7 until you have seen it:
    - At the start both PWM pins (D9, D10) are LOW and both brake pins (D8, D12) HIGH, which is "off". D6 and
      D13 are inputs.
    - D2 is the stop, LOW = stop, **without** the internal pull-up. After a stop, a fault (D6 or D13 LOW, of
      either motor) or a reset nothing runs until a new `f` or `r`. What you typed before it was over does not
      count.
    - The duty goes up by a ramp, 5 s for the full range. To slow down or stop: PWM 0 with BRAKE LOW, [never
      a lower duty](../README.md#slowing-a-motor-down). The direction changes only at PWM 0, and the motor is
      driven again 2 s later at the earliest. **The sketch cannot see whether it stands:** if it still turns
      then, wait before you type `q` or `h`. The library's `brake()` [lets a G3 motor
      coast](https://github.com/feastorg/Slice_DCMT/issues/141): the sketch does not use it.
    - The hardware watchdog runs, 250 ms: the timers keep the PWM going when a sketch hangs. No wait is
      without a time limit.
    - It prints A0 to A3, HIGH (1) or LOW (0), with their internal pull-ups on: the encoder inputs.

    With everything off, clip the stop lead, closed, from the wire in J2's `5V` to J1 pin 6. B off. Switch A
    on, then USB. With the oscilloscope on the Nano's pins: D9 and D10 are LOW after the
    start and after a reset, D8 and D12 HIGH. Type `f`, and `q` when the line shows `+0%`: D10 shows a quarter
    of each period HIGH, and D12 is LOW. If not: change the sketch.

    **The encoder inputs.** `A` and `B` on J2 and J3 are empty: A0 to A3 are HIGH. **Fit and move the wires
    only with everything off,** USB too. J2's `0V` to its `A`: only A1 is LOW; to its `B`: only A0. J3's
    `0V` to its `A`: only A3; to its `B`: only A2. J3's `5V` to `0V` reads 4.9 to 5.1 V. If not: check that
    terminal's joint. Then switch off, and take the wire out.

12. **PWM on the resistors.** Switch off. The four resistors in series on MOT 1, B on J4, minus first,
    polarity checked again, 12 V, limit 0.6 A. Switch on, close the stop lead. `f`: the meter shows 0 V.
    `q`, once the line shows `+0%`: 2.8 to 3.1 V, and A7 prints about 9. `h`: 5.8 to 6.1 V, and A7 about 18
    (all calculated). Then `x`, and `r`: the same with a minus. If one direction reads about 9 V at 25 %: the
    sketch turns the duty round. Change it before any motor.
13. **The stop with the sketch.** Switch on, close the stop lead. At 50 %, open it: 0 V at once. Close it
    and wait 10 s: **it stays at 0 V** until you type `f`, and `h` once the line shows `+0%`. Press the
    Nano's reset button at 50 %: 0 V, and it stays there. Type `HANG` at 50 %: 0 V within two seconds, and
    it stays there. If the voltage comes back by itself, or stays: change the sketch, and connect no
    motor. Steps 12 and 13 again on MOT 2: type `2` first, also after each reset. B on J6, minus first,
    polarity checked again. The current sense is then A6.
14. **A motor.** Switch off, and take the resistors off. Clamp the motor, nothing on its shaft, and connect
    it to MOT 1. B on J4, minus first, polarity checked again, limit 2 A. Oscilloscope on J4, `+` and `-`.
    - Switch on with the stop lead **open**, then close it: the motor stands still. If it moves: B off.
    - `f`, and once the line shows `+0%`, `q`, then `h`: it turns, and B stays below its limit. `x`: it
      halts at once, and J4 stays under 13 V. Above that: B off, as the sketch then lowers the duty
      instead. Once it stands, the same with `r`.
15. **Stop the motor.** At 50 %, open the stop lead: it brakes and stands. Close it: it stays still. At 50 %
    again, take USB out: it keeps turning, as A feeds the Nano. Now A off: it coasts, as the Nano is gone. A
    on again: it stays still. If it ever starts by itself: B off, and do not use the sketch. Then MOT 2,
    with `2` typed first and B on J6, minus first, polarity checked again.
16. **On a Loaf** with its
    [e-stop](https://github.com/feastorg/Loaf_x004/blob/main/docs/controller-wiring/index.md#e-stop) wired
    and no other Slice in it. Switch off, S1 and S2 on `EXT`, take A's wires, the stop lead **and J2's two
    wires** off. JP1 is open. B stays on J6, or on J4 if the motor is on MOT 1, and its minus goes nowhere
    else: joined to the Loaf's, the bus ground carries motor current. Seat the Slice with the Loaf off and
    its stop pressed. B on, Loaf on: the motor stands still. Release the stop: still. USB in, `2` if the
    motor is on MOT 2, `f`, and `q` once the line shows `+0%`, press the stop: it brakes. Release it: it
    stays still. If it turns with the stop pressed: B off, and look at JP1. In both cases B off, USB out,
    Loaf off.

## At its limits

Switch off. Take the motor and the Nano out, and go back to A on J1, polarity checked again, and the strips,
wires and stop lead of step 5.

17. **3 A.** Two of the 8.2 Ω **in parallel**, 4.1 Ω, on MOT 1. B on J4, minus first, polarity checked
    again, limit 3.5 A. Switch on, close the stop lead: B shows 2.7 to 3.1 A, and the socket's hole A7 reads
    1.3 to 1.6 V. `M+` to `M-` reads at most 0.5 V less than J4 `+` to `-` (calculated). The two resistors
    take 17 W each.
    - 30 minutes, and stay beside it. **Write the room temperature down.** Read S1, F1, U2, U7 and R1 after
      5, 15 and 30 minutes. **Open the stop lead at 65 °C on S1,** the most its maker allows, or at 85 °C on
      anything else, my own limit. Then check that part's joints.
    - Switch off, let it cool, and prove S1 again without power, as in step 2: on `EXT` open to pin 2 of J1,
      on `BUS` open to J4 `+`. If it is not open: replace it. Back to `EXT`. Then MOT 2 on J6, with S2, F2,
      U3, U8 and R2.
18. **24 V.** Switch off, and **take the two resistors off: at 24 V they would take 6 A.** B's wires off J4.
    Set B to 24.0 V on the meter, limit 1 A, output off. Never above 26 V: D20 and D21 conduct from about 29
    V. The four resistors **in series**, 32.8 Ω, on MOT 1. S1 stays on `EXT`. B back on J4, minus first.
    Switch on: 0 V. Close the stop lead: 23.3 to 24.2 V, B shows 0.69 to 0.78 A, and A7 reads 0.33 to 0.41
    V. Open it: 0 V at once. Five minutes, then switch off. The same on MOT 2. Then take everything off, and
    set B back to 12 V before anything else is connected.

**If you have an electronic load** for 50 W or more, it can replace the two resistors in step 17, in
constant current: connect it with everything off, plus to `M+`, minus to `M-`, and leave D11 on GND. Set 0 A
before every closing of the stop lead and after every stop, and once the voltage is steady raise it slowly
to 3.0 A. Never use it with PWM.

**A board that passes this page is still not ready for** both motors at 3 A in the closed case, 3 A with
PWM, 1.5 A from `BUS`, a motor on more than 12 V, or running unattended.

## Results

| What | Expected | Read | Date |
| --- | --- | --- | --- |
| Board number, sketch commit, instruments | | | |
| 2: S1 and S2, contacts | as the label says | | |
| 2: J4 and J6, `+` to `-`, fuses in | climbs above 1 kΩ | | |
| 3: +5V comes, reads, goes | 7.2 to 8.1 V, 4.9 to 5.1 V, 6.0 to 7.4 V | | |
| 5 to 8: `M+` to `M-`, stop closed / open | ±11.6 to 12.1 V / 0 V | | |
| 9: J1 pin 2 on USB alone, 1 kΩ, S1 and S2 on `BUS` | under 0.5 V | | |
| 10: peak on +5V | under 5.5 V | | |
| 12: 0 / 25 / 50 %, both directions | 0 / 2.8 to 3.1 / 5.8 to 6.1 V | | |
| 14: J4 while the motor stops | under 13 V | | |
| 17: S1 / S2 / hottest other part at 3 A, and the room | below 65 °C / 65 °C / 85 °C | | |
| 4, 5, 6, 7, 9, 11, 13, 15, 16 and 18: as written | yes | | |

Write a [bench record](bench/README.md) of the session as well.

The firmware's host tests, which CI runs on every firmware change, are described in
[`firmware/test/host/README.md`](../firmware/test/host/README.md). The bench sketch has its own, in
`firmware/g3-bench/test/host/`.
