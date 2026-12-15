---
title: "2026-12-14: hardware I2C, added pull-ups and software I2C on the shifted bus"
parent: Bench Records
---

# 2026-12-14: hardware I2C, added pull-ups and software I2C on the shifted bus

**Status: complete.** On the shifted bus, with the board, firmware and capture of the #119 bisect, the Pi 4's hardware I2C controller lost 186 and 193 of 1335 GET_STATE replies (13.9 % and 14.5 %), with or without 4.7 kΩ added pull-ups. The `i2c-gpio` software controller on the same pins lost none: 0 of 1323 at about 50 kHz and 0 of 1392 at about 100 kHz, with the SCL rates as set, not measured. No reply in any run passed the CRC with wrong values.

**Verifies:** #145 (pull-ups and a software I2C controller against #119's corrupted replies). Refs #119.
**By:** @CameronBrooks11

## Setup

| | |
| --- | --- |
| Firmware | Slice_DCMT `e22d915` (#118), env `gen2_nanoevery`, no extra flags: address 21, the speed loop on (the Nano Every default), module major 3. 32791 B flash, hex md5 `d382ecdf…`. bread-crumbs-contracts 0.13.0, bread-slice-core 0.2.0, CRUMBS 0.17.0, DCMotorServo 2.0.1, Encoder 1.4.4, LMD18200 0.1.5, PID 1.2.1, platform atmelmegaavr 1.10.0. The board of the [#119 bisect](https://github.com/feastorg/Slice_DCMT/issues/119), on the same firmware: it already answered major 3 with caps `0103ff2f0000` before this flash |
| Flashing | over the Nano Every's USB from a workstation, avrdude for the ATmega4809, written and verified with its fuses. USB unplugged for every capture |
| Board | gen2 DCMT, Arduino Nano Every (ATmega4809), I2C address 21. The same encoded motor as the #119 bisect on motor 1; motor 2 braked |
| Bus | the shifted bus, as CRUMBS `docs/platform-setup.md` "Measured buses" describes it: the Pi joins an x004 Loaf backplane through a four-channel BSS138 level shifter. This board was the only Slice on it |
| Controller | Raspberry Pi 4 Model B Rev 1.5, Debian 13, kernel 6.18.50+rpt-rpi-v8, `core_freq_min=500`. Python 3.13.5, crumbs-i2c 0.16.2, bread-crumbs-contracts 0.11.0, through the #119 capture: [`bisect_capture.sh`](assets/2026-12-14-i2c-controller-comparison/bisect_capture.sh), the 11-29 [`replylog3.py`](assets/2026-11-29-gen1-nano-speed-loop/replylog3.py) and [`passscan.py`](assets/2026-12-14-i2c-controller-comparison/passscan.py) |
| Capture | per run, `bisect_capture.sh`: clear the faults and the watchdog trip, arm a 1000 ms lease with flags 0, speed mode, motor 1 at 120 RPM, motor 2 braked. Then `replylog3.py` polls GET_STATE and GET_WATCHDOG at address 21 every ~100 ms for 180 s with the binding's retries off, logging every raw read. Afterwards, motor 1 braked, the setpoint 0, the lease off |

The controller per run:

| Run | Controller in the Pi's `config.txt` | Added pull-ups |
| --- | --- | --- |
| 1 | `dtparam=i2c_arm=on`, `dtparam=i2c_arm_baudrate=50000` (`i2c-bcm2835`) | none: the shifter board's only |
| 2 | as run 1 | 4.7 kΩ from SDA to 5 V and from SCL to 5 V, on the bus (Slice) side of the shifter |
| 3, 3b | `i2c_arm` off; `dtoverlay=i2c-gpio,bus=1,i2c_gpio_sda=2,i2c_gpio_scl=3,i2c_gpio_delay_us=10` (about 50 kHz) | none |
| 4 | as run 3 with `i2c_gpio_delay_us=5` (about 100 kHz) | none |

Run 3 used the pull-ups of whichever of runs 1 and 2 failed less: run 1, none added. For runs 3, 3b and 4, `/dev/i2c-1` was the `i2c-gpio` adapter (`100000002.i2c` in `i2cdetect -l`, `i2c-bcm2835` not loaded), and for run 4 the device tree read `i2c-gpio,delay-us` 5. The SCL rates are the overlay's nominal ones; none was measured.

## Steps and Results

"Failed" is `replylog3.py`'s count: GET_STATE polls whose reply failed the length or CRC check.

| Run | Start | Controller | GET_STATE failed | Lease trip, faults | Result |
| --- | --- | --- | --- | --- | --- |
| 1 | 21:22:39 | hardware, 50 kHz | 186 / 1335 (13.9 %) | none | corrupted |
| 2 | 21:49:49 | hardware, 50 kHz, + 4.7 kΩ | 193 / 1335 (14.5 %) | none | corrupted |
| 3 | 22:12:03 | `i2c-gpio`, delay 10 µs | 0 / 1324 | a lease trip at 22:13:12, 69 s in (Notes); faults 0 | 0 failed, 510 of the polls with motor 1 turning |
| 3b | 22:16:17 | as run 3 | 0 / 1323 | none | clean |
| 4 | 22:38:59 | `i2c-gpio`, delay 5 µs | 0 / 1392 | none | clean |

Times are the controller's clock. Each run lasted 180 s, with the longest gap between polls 130 to 137 ms. Run 4 fit more polls into the 180 s, presumably because each transaction is shorter at the higher clock.

For comparison, the #119 bisect table's baseline, main with the speed loop at 120 RPM on 11-08, failed 322 of 2225 (14.5 %).

### Failure kinds, runs 1 and 2

**GET_WATCHDOG, exact.** The board's watchdog reply was the same for the whole capture: `027d0501e8030000d7` (armed, 1000 ms, not tripped, 0 trips). So [`wdogdiff.py`](assets/2026-12-14-i2c-controller-comparison/wdogdiff.py) compares every failed read with it byte for byte.

| Run | Reads compared | Intact | Top bit toggled in one byte | In two bytes | Top bit + 0xFF bytes | Bytes turned 0xFF | Other |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 1334 | 1228 | 102 | 1 | 0 | 3 | 0 |
| 2 | 1333 | 1252 | 75 | 3 | 1 | 0 | 2 |

The top bit went both ways: set 45 times and cleared 59 in run 1, set 39 and cleared 43 in run 2. In run 1 the toggled bytes were the length byte (26), the timeout (33 and 19), the trip count (2) and the CRC (29). One read in run 1 and two in run 2 differed from the expected reply in more than 4 bytes and were not counted.

**GET_STATE, estimated.** Its values change from read to read, so there is no reply to compare with. [`failkind.py`](assets/2026-12-14-i2c-controller-comparison/failkind.py) instead finds the fewest top-bit toggles, 1 to 3, that make a failed read's CRC pass. A CRC-8 passes a wrong frame about 1 time in 256, so roughly 9 % of the one-byte fits, and more of the two- and three-byte fits, can be coincidences.

| Run | Failed GET_STATE reads | One byte | Two bytes | Three bytes | 0xFF tail | Fits only to another opcode |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 186 | 175 | 2 | 2 | 3 | 4 |
| 2 | 194 | 182 | 6 | 1 | 1 | 4 |

"Fits only to another opcode" are failed reads whose only fit gives a frame with opcode `0x00` or `0xfd`, not GET_STATE's `0x80`. Those fits are almost certainly coincidences, and these reads are counted here as failed GET_STATE reads of unknown kind. `failkind.py` counts 194 failed reads in run 2 where `replylog3.py` counts 193, by its own reading of which reads were GET_STATE.

No read in any run passed the CRC with values the board was not in.

## Raw Output

All in [`assets/2026-12-14-i2c-controller-comparison/`](assets/2026-12-14-i2c-controller-comparison/):

- `run145-1.out` … `run145-4.out` and `run145-3b.out`: each run's console output, including the setup acks, the end state and `passscan.py`'s scan.
- `bisect-145-runN.txt`: `replylog3.py`'s events, and `bisect-145-runN-raw.txt`: every raw read, GET_STATE and GET_WATCHDOG alternating, for N = 1, 2, 3, 3b and 4.
- `bisect_capture.sh` and `passscan.py`: the #119 capture as run. `replylog3.py` is the 11-29 record's copy, unchanged.
- `failkind.py` and `wdogdiff.py`: the classifiers behind the failure-kind tables, run as `python failkind.py RAW EXPECT_WDOG` and `python wdogdiff.py RAW EXPECT`.

## Not Checked

- The SCL rate of any run. Runs 3 and 4 give the overlay's delay, not a measured clock, and the hardware runs rely on the configured 50 kHz.
- The direct bus, the other Slices, and the classic Nano.
- Longer captures than 180 s, and other speeds or firmware.
- Which side corrupts the replies on the hardware controller. These runs show that changing the controller removes the corruption on this bus and board, and that the added pull-ups do not change its rate.

## Notes

- **Run 3's lease trip.** At 22:13:12, 69 s into run 3, the board reported its watchdog tripped (`01e8030101`) and braked motor 1. The controller polled without a break through it (the longest gap 137 ms), and every reply before the trip was valid. The board's 1000 ms lease tripped while being fed. That is the false trip of feastorg/bread-slice-core#6, fixed in bread-slice-core 0.2.1, and this build of `e22d915` has 0.2.0. The 510 polls before the trip had 0 failures, as did the 814 after it with the board braked. Run 3b, the same setup, ran its 180 s without a trip. The capture's end-of-run setpoint command in run 3 was refused (status 2, reason 2) because of the trip.
- **`passscan.py`'s watchdog check.** It expects the watchdog reply `01e8030002`, the #119 board's state on 11-21 with 2 past trips. This freshly flashed board answered `01e8030000` in runs 1 and 2, and `01e8030001` after run 3's trip, so the scan flags every watchdog reply as "passed CRC but wrong" (1228, 1252, 1324, 1323 and 1392). Every flagged reply is the board's correct state:
  - runs 1 and 2: all 1228 and 1252 are `027d0501e8030000d7`;
  - runs 3b and 4: `wdogdiff.py` finds all 1323 and 1392 intact against `027d0501e8030001d0`.

  Run 3's 814 flagged GET_STATE replies are the braked state after its trip.
- **Afterwards**, the Pi went back to hardware I2C for a check, then, on 12-15, to `i2c-gpio` at delay 10 µs for good.
