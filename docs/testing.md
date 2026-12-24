---
title: "Testing Instructions"
description: "Hardware and firmware testing checklist and procedures."
---

Testing procedures for this Slice. Covers manual validation and optional automated checks.

## Hardware Checklist

- [ ] Visual inspection (solder joints, polarity, orientation)
- [ ] No shorts across power rails
- [ ] All headers and connectors populated

## Power-On Verification

1. Set S1 and S2 to `EXT`, with nothing on J4 to J7, and plug the Slice into a Loaf with its
   12 V on. The board has no separate logic power input. To run it on the bench from the Nano's
   USB, take it off the Loaf first (see the README).
2. Confirm LED heartbeat (G2/G3 only — G1 has no LED, see [Hardware Revisions](hardware-revisions.md)).
3. Measure +5V between `5V` and `0V` at J2 or J3. The board has no test points.
4. With this Slice alone on the Loaf and nothing on its outputs: USB in, then switch the 12 V
   on, with an oscilloscope on +5V. The peak stays under 5.5 V. This once: normally switch the
   Loaf on first.

## First thermal check (G3)

Run one motor, then both, at 3 A from J4 and J6 in the closed case until the temperatures settle. Record
the room temperature and the temperature of S1 and S2, U2, U3, U7 and U8, C5 and C10, and F1 and F2. **S1
and S2 may reach 65 °C at the most** (C&K 1000 series). They sit beside the shunts.

## Functional Tests

| Test        | Method                            | Expected Result                     |
| ----------- | --------------------------------- | ----------------------------------- |
| UART output | Connect USB-Serial, open terminal | Data output at expected baud rate   |
| Input test  | Drive digital/PWM input           | MCU registers or reacts accordingly |
| Output test | Scope or multimeter at output pin | Output toggles or changes as coded  |

## Firmware Regression

Host tests build the firmware's sources against the real CRUMBS core and run
them on the host. CI runs them on every firmware change. See
[`firmware/test/host/README.md`](../firmware/test/host/README.md).

```bash
cd firmware
pio pkg install -e gen2_nano
make -C test/host
```

## Bench Records

Each bench session on real hardware is written up in [`bench/`](bench/README.md),
with a table of all records there.

## Test Setup

<!-- insert annotated image of bench setup under docs/assets/ and insert here -->
