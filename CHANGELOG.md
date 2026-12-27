# Changelog

All notable changes to Slice DCMT are documented here.

This project did not use formal release tags through most of its history, so this changelog is organized by dated development eras rather than semantic-version releases.

## [Unreleased]

### Added

- **A bench test sketch for G3**, `firmware/g3-bench/`, a PlatformIO project of its own
  for steps 11 to 16 of the first power-up (`docs/testing.md`). It is not the G3
  firmware (#18), and it has not run on a board. No existing environment changes.

- **Serial `OFF` brakes both motors in every mode**, as an e-stop press does, and
  counts at the end of any line, however old or damaged. It follows the serial
  rules of bread-infra's `spec/slice/firmware.md`. The brakes stay engaged until
  they are released.

- **Per-motor control modes (module major 5, bread-crumbs-contracts 0.15.0,
  bread-crumbs-contracts#88).** Breaking: a controller built for major 4 refuses this
  firmware.
  - `SET_MODE` is `[mode1][mode2]`. A motor runs closed loop only when its
    port is built as an encoder. A closed mode for a motor without one is
    refused `NOT_BUILT`, and a refused frame changes neither motor.
  - GET_STATE reports `mode1` and `mode2`, and `spdN` only for a motor in
    closed-loop speed.
  - `SET_OPEN_LOOP` drives each open-loop motor. A nonzero PWM for a motor
    in a closed mode is refused `WRONG_MODE`, with neither PWM applied.
  - Closed loop is built when either port is an encoder, not only both.
    `gen1_nano_m1enc_speed` builds port 1 as an encoder with the speed loop
    and port 2 empty, on a classic Nano.
  - Serial `MODE=<m1>,<m2>` sets each motor; `MODE=<m>` still sets both.
  - Holds and faults stay board-wide: an e-stop, a watchdog trip or a stall
    on the closed-loop motor brakes both motors.
  - `test_per_motor_modes` runs on every env set, including the new
    `_m1enc` envs.

- **GET_CAPS reports each motor's encoder** (`DCMT_CAP_ENCODER_M1` bit 15,
  `DCMT_CAP_ENCODER_M2` bit 16, bread-crumbs-contracts#87). Each bit is set
  when that port is built as an encoder, closed loop or not, so a build with
  port 1 empty and port 2 an encoder advertises motor 2 only (`0x105E3`).
  A NONE or ANALOG port's position reads 0.

- **`gen1_nano_speed` and `gen2_nano_speed` build the speed loop on a
  classic Nano**, which the default classic-Nano builds leave out. A
  classic Nano polls its encoders, so speed mode keeps its counts (within
  1-2 %) only up to about 4200 counts/s at the encoder
  (`docs/bench/2026-11-29-gen1-nano-speed-loop.md`).

- **A build flag inverts each port's encoder direction** (#124).
  `DCMT_PORT1_ENCODER_INVERT=1` or `DCMT_PORT2_ENCODER_INVERT=1` swaps
  the two pins handed to that port's Encoder, so a harness that counts
  against its motor's drive needs no rewiring. It's a build error on a port
  not built as an encoder. Such a build prints `ENCn: inverted` at boot and
  appends `ENCn:INV` to each `READ` line; nothing changes on I2C. The
  default builds are unchanged.

- **SET_SPEED_FF sets the speed loop's feedforward** (`DCMT_OP_SET_SPEED_FF`,
  `DCMT_CAP_SPEED_FEEDFORWARD`, bread-crumbs-contracts#75). Per motor: the
  static PWM, the output RPM per PWM step above it (x1000) and the bound on
  the PI trim. The firmware stores them and applies them on the next
  speed-mode pass, converting RPM per PWM to DCMotorTacho's counts/s per
  PWM with each motor's CPR. Until a controller sends it the loop is a
  plain PI (no feedforward, trim 255, no bound). A payload that isn't 8
  bytes is refused `MALFORMED`, and a build without the speed loop refuses
  it `NOT_BUILT`; the capability bit is advertised only where the speed
  loop is built. Serial `SPEEDFF=static1,rpp1,trim1,static2,rpp2,trim2`
  does the same, with `rpp` in RPM per PWM step. `firmware/README.md`
  describes calibrating it from an open-loop PWM sweep.

- **`docs/hardware-revisions.md` records the motors' PWM frequencies**
  (#68). On the Nano, motor 1 (D6, Timer0) switches at 976.6 Hz and
  motor 2 (D10, Timer1) at 490.2 Hz; on the Nano Every both are
  976.6 Hz. Computed from the cores' timer setup.
- **`docs/hardware-revisions.md` gives each encoder header's terminal
  order and MCU pins on G1, G2 and G3** (#19), in one frame all three
  boards share, read from the board files. The upper header is firmware
  motor 1 on every generation. The terminal order and the A/B transposition
  at the MCU are now described as the two separate facts they are.
- **`docs/architecture.md` is filled in**: connectors, MCU pins, power
  domains per generation, the firmware's structure and the board outline.
  `slice.yaml` lists the two encoder inputs.
- **`docs/hardware-revisions.md` lists the silkscreen and supply-header
  traps** found in the board files. G2's separate-supply terminals are marked
  with reversed polarity. G1's 3-pin supply header ties the two supplies
  together if a shunt is fitted on pins 1–2. G2's encoder labels `A1`/`B1`
  are not Arduino pin names. G2 also marks motor polarity opposite to G1,
  which points to reversed motor leads as the G2 encoder compensation (#19).
  That is still to be confirmed on a board.
- **Stall faults** (#64, `DCMT_CAP_FAULTS`, bread-crumbs-contracts#69).
  DCMotorServo's stall detection is on for both motors in closed loop: a
  motor driven for `DCMT_STALL_TIMEOUT_MS` (1000 ms) without its encoder
  moving `DCMT_STALL_MIN_COUNTS` (4) counts latches `DCMT_FAULT_M1_STALL` or
  `_M2_STALL`. A fault brakes both motors and holds as a watchdog trip does;
  `SET_OPEN_LOOP`, `SET_SETPOINT`, `SET_MODE` and any brake release are
  refused `BREAD_REFUSE_FAULT` until `BREAD_OP_CLEAR_FAULTS` or serial
  `FAULTCLEAR`, which resume nothing. `BREAD_OP_GET_FAULTS` reports the bits;
  GET_STATE stays 20 bytes. Serial `READ` ends with `FAULT:0x<bits>`. The
  thresholds are build flags and starting values, not measurements. Before,
  a stalled motor, or one with a dead encoder, was driven at up to PWM 150
  for as long as closed loop ran, and the 4 s hold of #89 lunged on release;
  it now latches after 1 s and stays braked. A hold under the timeout no
  longer overshoots on release either (#89, below).
- **A command lease for the watchdog** (`DCMT_CAP_WATCHDOG_LEASE`,
  bread-crumbs-contracts#63). A 3-byte `SET_WATCHDOG` with
  `BREAD_WATCHDOG_FLAG_COMMANDS_ONLY` lets only `SET_OPEN_LOOP`, `SET_BRAKE`,
  `SET_MODE`, `SET_SETPOINT` and `SET_WATCHDOG` refresh it, so a poller that
  outlives the control path no longer keeps the motors driven. The 2-byte
  form and serial `WDOG=` end the lease; an undefined flag is refused and arms
  nothing.
- **SET_SETPOINT names its loop** (#57, `DCMT_CAP_SETPOINT_LOOP`). The
  5-byte form `[loop:u8][target1:i16][target2:i16]` writes only that loop's
  setpoints, `DCMT_PID_LOOP_POSITION` in counts or `DCMT_PID_LOOP_SPEED` in
  RPM; the 4-byte form now writes the position setpoints only. Before, the
  4-byte form wrote both, so a position target became the speed request at
  the next switch to closed-loop speed: 5000 counts became a 5000 RPM
  request. Other lengths are refused `MALFORMED`, an
  undefined loop `UNDEFINED_VALUE`, and loop SPEED without the speed loop
  `NOT_BUILT`. A controller that set speed through the 4-byte form now gets
  speed 0 (bread-crumbs-contracts `docs/capabilities.md` lists this as a
  fail-safe change).
- **Bench records** in `docs/bench/`: one file per session on real
  hardware, indexed in `docs/bench/README.md`, following bread-infra's
  `spec/slice/bench-records.md`. The first is a backfill of the 2026-10-20
  results posted on #45 and #55.
- **Host tests** (#58). `firmware/test/host` builds the firmware's own
  sources against the real CRUMBS core and the contracts headers, with the
  Arduino core and motor libraries stubbed, once per PlatformIO env. The
  first tests cover command dispatch (#45) and the boot status LED. CI runs
  them beside the four builds.
- **Motor host tests** (#94). `make -C firmware/test/host motor` builds the
  firmware with the real DCMotorServo, DCMotorTacho and PID_v1 from libdeps
  in place of their stubs, against a first-order model of each motor, for
  the two Nano Every envs. The default target runs them after the stub
  tests, so CI does too. They cover the speed entry after open-loop travel
  (#62) and pin today's 60 RPM shortfall (#90) and post-stall overshoot
  (#89).
- **Builds for motors without encoders** (#106, step 1). `DCMT_PORT1_INPUT`
  and `DCMT_PORT2_INPUT` choose what each encoder header carries:
  `DCMT_INPUT_ENCODER` (the default) or `DCMT_INPUT_NONE`. A port built
  `NONE` constructs no Encoder, so it claims no pins, and its motor's
  position reads 0. Closed loop is built only when both ports carry an
  encoder. Otherwise GET_CAPS reports level 1 with flags `0x5E3`, without
  `DCMT_CAP_FAULTS` since only closed loop latches a stall, and
  `SET_MODE` position or speed, `SET_SETPOINT` and `SET_PID` are refused
  `BREAD_REFUSE_NOT_BUILT`; over serial, `MODE=POS`, `M1POS=`, `M2POS=`
  and `PIDPOS=` are absent. The position branch is compiled out, so a
  closed-loop mode that got past the refusals would fall back to braked
  open loop. New envs `gen1_nano_noenc`, `gen2_nano_noenc`,
  `gen1_nanoevery_noenc` and `gen2_nanoevery_noenc` set both ports `NONE`.
  Before, a board with no encoders advertised closed-loop position (and
  speed on the Nano Every) that it couldn't run, and the host had to be
  told `encoders: false`. The four default builds are byte-identical to
  before.
- **A CI check that the default firmware is unchanged**
  (`.github/workflows/firmware-identity.yml`). On a PR that touches
  `firmware/`, it builds the four default envs at the base and at the PR
  in one job, and puts each `firmware.hex` hash in the job summary. With
  the `firmware-unchanged` label, any difference fails the check.
- **Analog inputs on the encoder headers** (#106, step 2,
  `DCMT_CAP_INPUTS`). `DCMT_INPUT_ANALOG` is a third value for
  `DCMT_PORT1_INPUT` and `DCMT_PORT2_INPUT`: the port builds no Encoder and
  reads both of its pins, port 1 A2/A3 and port 2 A0/A1. `loop()` takes one
  `analogRead()` per pass, round-robin over those pins, and publishes each
  pin's mean of 16 reads, rounded. `DCMT_OP_GET_INPUTS` (0x81, through
  SET_REPLY) answers `[valid][bits][p1a][p1b][p2a][p2b]` from
  bread-crumbs-contracts 0.12, with a pin's valid bit set from its first
  average and `bits` 10; a pin that isn't analog reads 0 with its bit clear.
  The Nano Every sets `analogReference(VDD)` at setup. An analog port
  means an open-loop-only build, as `NONE` does, and GET_CAPS adds
  `DCMT_CAP_INPUTS` (flags `0x15E3`). Builds without an analog port don't
  register GET_INPUTS or advertise the flag. New envs `gen1_nano_analog1`,
  `gen2_nano_analog1`, `gen1_nanoevery_analog1` and
  `gen2_nanoevery_analog1` set port 1 `ANALOG` and port 2 `NONE`, for the
  turbidity sensor board. The four default builds are byte-identical to
  before. Host-tested only: the bench gate in #106 (a known voltage against
  a multimeter, and encoder counts per turn with the reader running) is
  still to do.

### Fixed

- **Serial lines that are not whole or not new no longer run.** A line begun
  before an e-stop, a watchdog trip or a motor fault ended ran after it, so half a
  `BRAKE1=` and a `0` after the release let a brake go. Such a line now answers
  `ERR: STALE, send it again`. A line over 63 characters ran its first 63 and one
  with a zero byte the part before it: both now answer `ERR: line too long`. Half
  a line waited for its end for ever: it is dropped after 5 s. A full receive
  buffer went unnoticed: both motors now brake, and input is dropped until the
  line has been idle for 100 ms. Whole, new lines answer as before.
- **No foreign copper under the fuse holders on G3.** The fuses' blades are
  7.5 mm long and the holders 7.37 mm high, so the tips can touch the board,
  and `GNDPWR` lay beside them under the solder mask: a short there would be
  ahead of the fuse. Each blade now has only its own net under it on the top
  layer, and rule areas keep the rest out. `slice.yaml` gives F1 and F2 their
  height with a fuse in, 16.3 mm.
- **USB no longer feeds the 12 V bus on G3.** With USB in and the 12 V gone,
  the 5 V buck's upper body diode put about 4 V on +12V (calculated), and on
  the drivers with S1 or S2 on `BUS`. D22, a B340A in front of the buck,
  blocks it. A motor on `BUS` still runs again when the 12 V returns, if its
  PWM is on.
- **The command watchdog no longer trips while it is being fed**
  (bread-slice-core 0.2.1, feastorg/bread-slice-core#6). The watchdog check read
  `millis()` before masking interrupts, so an I2C stamp landing in between,
  just after a millisecond tick, read as about 49 days elapsed and tripped
  it. A board polled every 2.5 s with a 10 s lease latched such a trip
  after 29 min idle. The firmware's own code is unchanged; the fix is in
  bread-slice-core.
- **The speed loop is no longer capped at the position servo's PWM limit**
  (#126). `DCMotorTacho` drives through the servo's limit, which was
  `DCMT_SERVO_MAX_PWM` (150) in every mode, so speed mode couldn't drive
  above PWM 150 (`docs/bench/2026-11-29-gen1-nano-speed-loop.md`, S2).
  Entering speed mode now sets the limit to
  `DCMT_SPEED_MAX_PWM` (default 255); any other mode restores
  `DCMT_SERVO_MAX_PWM`.

- **A long position move no longer stops past the target.** DCMotorServo
  moves to `^2.0.1` (feastorg/dcmotorservo#30). On 2.0.0 the position
  PID's integral wound up while the drive was saturated, so a 7282-count
  move on the bench stopped 48 counts past the target with no drive for
  60 s; 2.0.1 zeroes the integral while the drive is saturated
  (`docs/bench/2026-11-07-speed-ff-and-position.md`).
- **A TWI collision no longer locks up the I2C slave** (#101, Nano Every).
  framework-arduino-megaavr 1.8.8's `TWI_SlaveInterruptHandler` handles a
  collision or bus error without clearing the data or address interrupt
  flag, so the TWI slave interrupt fired without end. The build now
  compiles a copy of the core's `twi.c` in which both branches write 1 to
  `COLL` and `BUSERR` and `TWI_SCMD_COMPTRANS_gc` to `SCTRLB`, which clears
  the flag and waits for the next Start
  (`firmware/scripts/patch_megaavr_twi.py`). The core package is not
  modified, and the build stops if `twi.c` is not the 1.8.8 file.
- **An interrupt storm no longer leaves a motor running** (#101, Nano Every).
  An I2C collision during a slave transmit could leave the core's TWI slave
  interrupt firing without end. That held SCL low and starved `millis()`,
  so the command watchdog could not trip and the motor kept its PWM. Only
  the e-stop stopped it. `loop()` now watches the millis timer's interrupt
  flag; still pending on `DCMT_STARVE_PASSES` (50) passes in a row, it
  records the interrupt and TWI registers in `.noinit`, brakes both motors
  with interrupts off and lets the hardware watchdog reset the chip. The
  record prints at the next boot and on serial `STARVE?`. On the bench it
  caught one: `TWI0.SSTATUS 0xBB` (DIF, CLKHOLD, COLL), `TCB3.INTFLAGS`
  pending, `SREG` I set, `CPUINT.STATUS 0x00`, reset flag WDRF. This is the
  guard, not the cause: the core's collision and bus-error branches still
  leave the flag set.
- **Stale statements in `docs/hardware-revisions.md` and `slice.yaml`.** A
  `gen2` build on G3 no longer swaps motor 2's PWM and DIRECTION (it has
  not since the D10↔D11 rework, #18); the module version is `2.0.0`, not
  `1.0.0`; a G1 harness moved to G2 puts the encoder's supply on MCU pins
  rather than "5 V on GND"; and `slice.yaml` named only one of G2's two
  trace swaps and called the encoder compensation reversed motor leads,
  which is not recorded.
- **GET_STATE speed reads 0 once a motor stops at a speed setpoint of 0.**
  It used to keep the last running speed for as long as the setpoint
  stayed 0: in the host model (`test_speed_zero_reads_0`), `spd1` read 60
  two seconds after a stop from 60 RPM, with the shaft still. DCMotorServo
  1.2.1 keeps measuring while the setpoint is 0 (feastorg/dcmotorservo#18),
  and `firmware/platformio.ini` and `slice.yaml` now require `^1.2.1`.
- **The speed loop's integral no longer winds up against the lead cap**
  (#89). While a motor's position target sits `DCMT_TACHO_MAX_LEAD` counts
  or more from its encoder, the firmware runs that motor's speed PID with
  Ki 0 and the runtime Kp and Kd, so the integral is frozen, not reset. In
  the host model (`test_stall_release_89`), a shaft held for 0.9 s at
  60 RPM, under the stall timeout, peaked at 59.2 RPM in the 1 s after
  release from 52.0 before it, with Ki 0.01; it now peaks at 57.0. With a
  larger Ki the wind-up grows with it (#90). Runtime SET_PID speed gains
  still apply, clamped or not. Conditional integration belongs in DCMotorTacho
  (feastorg/dcmotorservo); this is a stopgap until it lands there.
- **Host tests rebuild after a library pin change** (#88). `pio pkg
  install` keeps a release archive's mtimes, so a plain `make -C test/host`
  kept linking objects built from the previous CRUMBS. A stamp of the
  installed library versions now rebuilds them.
- **Serial numbers are parsed strictly** (#60), with bread-slice-core's
  `parseLong()` and `parseFloat()`. The whole token must parse and be in
  range for its field, or the command is refused with no change and an
  `Ignored:` line. `M1POS=abc` used to command position 0, `M1POS=40000`
  wrapped to -25536, `WDOG=abc` disarmed the watchdog, and `PIDPOS=` took
  trailing junk, NaN, inf and negative gains. The ranges: PWM -255 to 255,
  refused where it used to clamp, as SET_OPEN_LOOP refuses it; positions
  and speeds -32767 to 32767, since -32768 is GET_STATE's invalid sentinel;
  `WDOG=` 0 to 65535; each PID gain 0 to 65.535, SET_PID's range. Flash
  grows by about 1 KB, mostly `strtol`.
- **A held shaft no longer lunges on release in speed mode** (#63). The
  speed loop drove its position target ahead of the encoder without
  limit, so on the 2026-10-22 bench a shaft held for ~10 s at 60 RPM ran
  at 240 to 285 RPM on release. Both speed loops now cap that lead at
  `DCMT_TACHO_MAX_LEAD` (300 counts), DCMotorServo's `setMaxLead()`. With
  that cap a 4 s hold showed no lunge. Nothing yet stops the drive into a
  stall (#64).
- **A burst of serial input no longer holds the loop** (#49). The serial
  reader handled every buffered line in one call, and each reply blocks
  once the transmit buffer fills, so the e-stop went unsampled until the
  whole burst was answered. A continuous stream could hold it until the
  1 s hardware watchdog reset the board. It now handles one line per loop
  pass, and the e-stop is sampled between lines.
- **Serial `M1PWM=`/`M2PWM=`, `PIDPOS=` and `PIDSPEED=` write under a
  masked window** (#37). The I2C handlers write the same fields from the
  TWI interrupt, so a `SET_OPEN_LOOP` or `SET_PID` landing mid-write could
  leave a PWM with one byte from each command, or a motor with gains from
  two commands. The PWM commands also check the mode inside that window,
  so a `SET_MODE` between the check and the write can no longer leave an
  open-loop PWM stored in closed loop.
- **GET_STATE `m1_pwm`/`m2_pwm` report the PWM the motors are driven at**
  (#61), as the contract describes them. They reported the open-loop
  request, so in position and speed mode they read 0 while the servo drove
  up to ±150. Every driver write and brake now goes through
  `motor1_write`/`motor1_brake` (and motor 2's), which record the clamped
  output or 0. The open-loop request stays in `slice.motorNPWM`. Right
  after a mode change, GET_STATE shows the old output until the next loop
  pass applies the new mode.
- **Serial `MODE=` clears the open-loop PWM when it leaves open loop**
  (#36), as I2C `SET_MODE` already did. Before, `M1PWM=200` then
  `MODE=POS` left GET_STATE reporting `m1_pwm=200` in position mode, and
  a later `MODE=OPEN` or `SET_MODE(0)` drove motor 1 at 200 with no new
  PWM command.
- **The status LED shows blue through boot again** (gen2). Since the e-stop
  sampling change (#47), the 1 s boot wait polls the e-stop, and
  `pollEStop()` also wrote the LED, so its first pass turned the boot blue
  green (or red) within microseconds. The LED update is now
  `updateStatusLed()`, called from `loop()` only: blue holds through the
  boot wait, and the first loop pass shows the e-stop state. A press during
  boot is still asserted at once; only its red waits for the boot wait to
  end.
- **A GET opcode sent as a command frame is refused** (#45). GET_STATE,
  GET_WATCHDOG and GET_CAPS are queries, answered through SET_REPLY. Sent
  as a command frame, nothing handled them, yet GET_ACK reported them
  applied. They are now refused with `BREAD_REFUSE_UNKNOWN_OP`, like any
  other opcode with no command behind it.
- **A frame typed for another family is rejected** (#45). The firmware
  never declared its type to CRUMBS, so a frame carrying RLHT's type was
  dispatched as a DCMT command, and the families' opcodes overlap. It now
  calls `crumbs_set_type_id(DCMT_TYPE_ID)`: such a frame is rejected with
  `CRUMBS_ACK_REJECT_TYPE` before any handler runs, and does not refresh
  the watchdog. Type `0x00` is still accepted. GET_ACK replies now carry
  type `0x02` instead of `0x00`.
- **Commands sent while the e-stop is held no longer run at the release**
  (#46, #30). The press braked the motors but left the brake flags and
  position setpoints alone, and every motion command sent during the hold
  was stored, so releasing the line ran the stored PWM, mode, setpoint or
  brake release; in position mode the motor drove back toward its old
  target. The e-stop now holds the way a watchdog trip does, as
  `DCMT_CAP_ESTOP_HOLD` defines it, and GET_CAPS advertises the flag:
  - the press sets both brake flags and moves the position setpoints to
    the encoders, besides zeroing PWM and speed setpoints as before;
  - while the line is held, SET_OPEN_LOOP, SET_MODE, SET_SETPOINT and a
    brake release are refused with `BREAD_REFUSE_ESTOP`, which wins over
    `BREAD_REFUSE_WATCHDOG_TRIP` when both holds are in force; the serial
    `MODE=`, `M*PWM=`, `M*POS=`, `M*SPEED=` and `BRAKE*=0` are ignored the
    same way. A SET_BRAKE that engages one brake and releases the other
    engages it, then refuses;
  - releasing the line moves nothing. Resume with SET_BRAKE(0,0), then
    setpoints, then the mode.
- **A brake release after a hold no longer drives back the creep**. After
  an e-stop release or a cleared watchdog trip, each motor's position
  setpoint now keeps following its encoder until that motor's brake is
  released or a new setpoint for it arrives, instead of stopping at the
  release, so SET_BRAKE(0,0) holds where the shaft is. This changes the
  watchdog path too: before, the follow stopped at the clear. A setpoint
  sent before the brake release ends the follow and stands as sent, so
  the brake release drives to it.
- **GET_STATE positions no longer freeze during a hold**: the hold
  publishes the encoder positions every loop.
- **An edge train on the e-stop line can no longer postpone the stop**
  (#39). The debounce restarted on every edge, so edges less than 25 ms
  apart kept the e-stop from asserting for as long as they lasted, whatever
  the line's level. The line is now sampled on every loop pass instead of
  edge-triggered: the first LOW sample asserts the e-stop, and release
  needs 25 ms with no LOW sample. The edge interrupt is gone. The
  trade-off: a LOW glitch of any length that a loop pass samples, such as
  driver noise on an unpressed line, now asserts the e-stop, where a
  glitch shorter than 25 ms used to be ignored; the outputs it zeroes stay
  zeroed until the controller sends new commands. `setup()` enables the
  pull-up first and samples the line through its 1 s boot wait instead of
  sleeping, so a line held at power-up asserts before `loop()` acts on any
  command; as before, it counts as one press in `estop_count`.
- **GET_ACK now reports a dropped SET as refused** (#43). Before this, no
  handler called `crumbs_refuse()`, and `on_crumbs_message`, registered as
  `on_message`, made CRUMBS count every decoded frame as applied. On
  dcmt0, a SPEED SET_PID with the speed loop not built, a SET_PID with
  loop `0x07`, a 12-byte SET_PID and opcode `0x3F` all read applied. Each
  early return now refuses with a `BREAD_REFUSE_*` reason
  (bread-crumbs-contracts `bread_refuse.h`):
  - `MALFORMED`: a payload that does not unpack, a SET_PID that is not 13
    bytes, a SET_WATCHDOG without its u16, a CLEAR_WATCHDOG_TRIP with a
    payload;
  - `WATCHDOG_TRIP`: SET_OPEN_LOOP, SET_MODE and SET_SETPOINT while a trip
    is held, and a SET_BRAKE that asks for a release then. That SET_BRAKE
    still engages any brake it names before it refuses;
  - `UNDEFINED_VALUE`: a SET_MODE or SET_PID loop the contract does not
    define, and a SET_OPEN_LOOP PWM outside `-DCMT_PWM_MAX` to
    `DCMT_PWM_MAX` (255). That PWM was clamped to ±255 before; now its
    motor keeps its PWM, the other motor still takes its own, and the
    frame is refused;
  - `NOT_BUILT`: SET_MODE closed-loop speed or SET_PID loop SPEED with
    `DCMT_ENABLE_SPEED_LOOP=0`;
  - `WRONG_MODE`: SET_OPEN_LOOP outside open loop;
  - `UNKNOWN_OP`: an opcode neither DCMT nor bread-common defines, refused
    in `on_crumbs_message`. Its watchdog stamp still runs first for every
    valid frame, a refused one included.

  GET_CAPS advertises `DCMT_CAP_REFUSES`. The serial console's `M1PWM=` and
  `M2PWM=` still clamp to ±255; they are not the I2C contract.

### Changed

- **Requires CRUMBS `^0.18.0` and bread-crumbs-contracts `^0.17.0`**
  (#166). CRUMBS 0.18.0 reserves opcode `0x00` for the version query, which
  the firmware already answers with `crumbs_build_version_reply()`, and
  contracts 0.16.0 and 0.17.0 change only RLHT and the controller-side
  getters, so no source changes. Every env's image is the same size as
  before.
- **Breaking: 32-bit positions (module major 4, bread-crumbs-contracts
  0.14.0, bread-crumbs-contracts#73).** A controller built for major 3 refuses this firmware, and
  one built for major 4 refuses major 3.
  - **GET_STATE** is 19 bytes, with the full encoder counts (i32, wrapping
    modulo 2^32) and a `flags` byte (`DCMT_FLAG_ESTOP`, `BRAKE1`, `BRAKE2`,
    `FAULT`) in place of `brakes` and `estop`. The setpoints are gone from
    it.
  - **GET_SETPOINTS** (`0x83`) reports both loops' stored setpoints, whatever
    the mode, including those a hold moves.
  - **SET_SETPOINT** has one 9-byte form, `[loop][target1:i32][target2:i32]`,
    with position targets to ±(2^24 − 1) counts and speed targets to ±32767
    RPM. A target out of range refuses the whole frame. The 4- and 5-byte
    forms are refused `MALFORMED`, and `DCMT_CAP_SETPOINT_LOOP` (bit 9) is no
    longer advertised.
  - **Serial `M1POS=`/`M2POS=`** take the same ±(2^24 − 1) range.
  - **A hold past ±32767 counts now holds where the shaft is.** Under
    major 3 every hold path stored the position clamped to i16 as the
    setpoint, so a brake release after an e-stop or trip in position mode
    drove the shaft back to 32767.
  - **The host-test stubs hold positions as `int32_t`,** AVR's `long`.
    `test_setpoint_loop`, `test_hold_past_i16` and the `_m2enc` env set
    cover the range, the wrap and the hold.

- **Breaking: the speed loop drives PWM directly (module major 3).**
  Requires DCMotorServo `^2.0.0` (feastorg/dcmotorservo#26) and
  bread-crumbs-contracts `^0.13.0` (`firmware/platformio.ini` and
  `slice.yaml`). The speed loop is now feedforward (SET_SPEED_FF) plus a PI
  trim on the measured speed, instead of a PID moving the position target.
  `DCMT_MODULE_VER_MAJOR` is 3, from the contracts, so a controller built
  for major 2 refuses this firmware rather than sending gains in the old
  units. SET_PID's speed gains, and serial `PIDSPEED=`, are now Kp in PWM
  per RPM and Ki in PWM per RPM-second; Kd is accepted and stored but
  unused. The defaults are Kp 0.6, Ki 3.0, Kd 0 (were 0.15, 0.2, 0.01 in
  the old units). In the host motor model with the model's feedforward and
  trim 20, 60 RPM is within 5 % 210 ms after the command, from 1.29 s on
  `main`; after a 0.9 s hold the peak 1 s speed is 60.8 RPM, from 61.8.
  At CPR 848 the old loop drove backwards for one sample on entering speed
  mode after some open-loop reverse timings (15 of 101 timings from 550 to
  750 ms); with this loop none does (`test_speed_entry_62 sweep`). Host
  model only; not yet run on a board.
- **The encoder counts per turn default to 848** (#103), from 798.
  `MOTOR1_CPR` and `MOTOR2_CPR` are the E-S Motor 36PG-3429-19-EN's
  measured counts per output turn
  ([record](docs/bench/2026-11-02-bus-lockup-and-cpr.md)); at 798 every
  RPM read and commanded was about 6 % high. Another motor sets its own
  with `-DMOTOR1_CPR=` / `-DMOTOR2_CPR=`.
- Requires bread-crumbs-contracts `^0.12.0` (`firmware/platformio.ini` and
  `slice.yaml`), the release that defines GET_INPUTS and
  `DCMT_CAP_INPUTS`. It is additive: the four default builds are
  byte-identical on 0.11.1 and 0.12.0.
- **The status LED shows amber on a firmware hold** (gen2). While a
  command-watchdog trip or a latched stall fault holds the motors, the LED
  is amber (red 50, green 16) instead of green; red still wins while the
  e-stop is held, and the LED returns to green once the trip and faults are
  cleared. It takes the colour from `bsc::StatusLed::stateFor()`, with the
  hold term `motorControlLogic()` uses. Requires bread-slice-core `^0.2.0`
  (`firmware/platformio.ini` and `slice.yaml`). The e-stop input keeps the
  internal pull-up.
  Host-tested only: the amber value is worked from the WS2812B datasheet and
  has not been seen on a board. Gen2 flash grows by 42 B and RAM by 1 B;
  gen1, which has no LED, by 2 B of flash and 1 B of RAM from the core's
  e-stop input.
- **Every motor-specific default is a build flag.** The position and speed
  PID gains, `DCMT_SERVO_PWM_SKIP`, `DCMT_SERVO_MAX_PWM`,
  `DCMT_SERVO_ACCURACY`, `DCMT_TACHO_INTERVAL_MS`, `DCMT_TACHO_MAX_LEAD` and
  `MOTOR1_CPR`/`MOTOR2_CPR` are now `#ifndef`-guarded in
  `config_hardware.h`, as the stall thresholds already were, so a build for
  another motor sets them with `-D` instead of editing the header. The
  defaults are unchanged: all four envs build byte-identical firmware.
- **The default speed Ki is 0.2, up from 0.01** (#90). With 0.01 the speed
  loop stayed P-only for seconds: in the host model 60 RPM sat at 75 % of
  the target 4-5 s after the command and closed the rest with a time
  constant of about 20 s. With 0.2 a 200 ms mean is within 5 % of the
  target 1.29 s after the command and within 1 RPM over 9-10 s. The value
  was chosen against a first-order model fitted to the single bench motor,
  so it is a starting point: `DCMT_SPEED_PID_KI` is now a build flag
  (`#ifndef`), and SET_PID / `PIDSPEED=` still set the speed gains at
  runtime. The config header and `firmware/README.md` say so for every
  motor-specific default.
- **Command opcodes come from the handler table** (feastorg/CRUMBS#124).
  `on_message` refuses UNKNOWN_OP any opcode without a registered handler,
  asked of CRUMBS with `crumbs_has_handler()`, in place of the hand-kept
  `is_command_op()` list. A command with no handler is now refused instead
  of answering APPLIED with nothing behind it: one whose registration
  failed, or one that lands at boot between `crumbs_set_callbacks()` and its
  registration. Requires CRUMBS `^0.17.0`. The gen1 Nano image grows by 14 B
  (22364 to 22378 B of flash).
- Requires bread-crumbs-contracts `^0.11.1` (`firmware/platformio.ini` and
  `slice.yaml`): 0.11.1 is the first to accept CRUMBS 0.17, and 0.11 the
  release that defines the setpoint-loop form of SET_SETPOINT (#57), the
  watchdog lease and the stall faults (#64). It is additive: DCMT advertises
  none of the new flags yet, and the gen1 Nano image is the same size as on
  0.10.0 (22344 B of flash).
- **The e-stop input, command watchdog and status LED come from
  bread-slice-core 0.1** (feastorg/.github#4). `bsc::EStop`,
  `bsc::bootWait()`, `bsc::CommandWatchdog` and `bsc::StatusLed` replace
  `pollEStop()`, the `wd*` globals, `slice.eStop`, `estopCount` and FastLED.
  The sampling, debounce, latch and colours are unchanged; what a press or a
  trip does stays here. Three differences:
  - the boot wait restamps the watchdog when it ends, so a
    `DCMT_WATCHDOG_BOOT_MS` under a second no longer trips on the first
    loop pass;
  - the press and the trip are latched, with interrupts off, before the
    motors are braked; they were latched after;
  - the timeout comparison runs inside the window that sets the latch.

  FastLED is gone from `lib_deps`; this replaces #55. Gen2 flash drops by
  2410 to 2422 B and RAM by 76 to 108 B. Gen1 has no LED; it grows by 310
  to 366 B of flash and 4 B of RAM for the core's e-stop and watchdog, which
  keep the pin, polarity and debounce as members where the old code had
  constants. New host tests cover the
  e-stop hold and the watchdog trip end to end.
- Requires DCMotorServo `^1.2.0`, LMD18200 `^0.1.5` and
  bread-crumbs-contracts `^0.10.0` (`firmware/platformio.ini` and
  `slice.yaml`; #63). `^1.0.1` let a tree with a cached 1.0.1 keep it,
  which drives forward at skip PWM for one cycle on every `run()` after
  `stop()`. 1.2.0 carries the speed-loop fixes behind #62
  (CameronBrooks11/DCMotorServo#12, CameronBrooks11/DCMotorServo#13) and
  `setMaxLead()`; 0.1.5 sets PWM low before releasing the brake.
  Contracts 0.10.0 only adds flags DCMT does not advertise.
- The PlatformIO platforms are pinned: `platformio/atmelavr @ 5.3.0` and
  `platformio/atmelmegaavr @ 1.10.0`, the versions local builds and CI
  already resolved. Before, a clean build took whatever platform release
  was newest, so the compiler and Arduino core could change between two
  builds of the same commit. A platform update is now a change to
  `firmware/platformio.ini`.
- Requires bread-crumbs-contracts `^0.9.0` (`firmware/platformio.ini` and
  `slice.yaml`), for `bread_refuse.h`, `DCMT_CAP_REFUSES` and
  `DCMT_PWM_MAX`.
- **Migrated to CRUMBS 0.16.0 and bread-crumbs-contracts 0.8.0** (was CRUMBS
  0.14.0 / contracts 0.6.0 in `firmware/platformio.ini`; `slice.yaml`
  `lib_deps` were stale at 0.12.4 / 0.4.3 and now match). The version reply's
  CRUMBS field reports 1600.
- **SET_PID adopts the contracts 0.7.0 layout (module major 2).** The payload
  is 13 bytes, `[loop:u8][kp1..kd2 u16 x1000]`: `dcmt_parse_set_pid_payload`
  rejects any other length, and `loop` (`DCMT_PID_LOOP_POSITION` or
  `DCMT_PID_LOOP_SPEED`) selects which loop of both motors the gains tune,
  leaving the other loop's gains unchanged. A loop the firmware does not
  define -- `DCMT_PID_LOOP_SPEED` when the speed loop is not built -- is
  rejected and nothing is applied. Was six `u8` gains x10 written to both
  loops at once. `DCMT_MODULE_VER_MAJOR` is now 2 (from contracts); a
  controller built for one major refuses firmware reporting the other.
- **GET_STATE carries `estop_count`.** The reply is the fixed 20-byte
  `dcmt_state` layout with `estop_count` at `DCMT_STATE_OFF_ESTOP_COUNT`: a
  count of hardware e-stop presses since boot, wrapping at 255, so a
  controller sees a press it did not poll during. A new volatile `estopCount`
  is incremented on the released->pressed transition in `processEStop()`,
  mirroring `wdTripCount`.

### Removed

- **The speed loop's lead cap and the integral freeze** (#63, #89).
  DCMotorServo 2.0 has no position target to cap, so `setMaxLead()` and
  `DCMT_TACHO_MAX_LEAD` are gone, and its conditional integration replaces
  the firmware's stopgap that ran the speed PID with Ki 0 while the cap
  clamped (`lead_capped()`, `speed_tunings()`). The trim bound from
  SET_SPEED_FF now limits what a held shaft banks. Stall detection (#64) is
  unchanged. Their host tests, `test_max_lead` and `test_speed_freeze`, go
  with them; `test_stall_release_89` still checks for no lunge after a
  short hold.

### Fixed

- **A build without `DCMT_HW_GEN` now fails instead of building gen1** (#17).
  `config.h` defaulted the generation to 1 when the flag was absent, so the
  `#error "Unsupported DCMT_HW_GEN value"` guards in `config_hardware.h`
  could only catch an out-of-range value, never a missing one. A gen2 board
  built outside the PlatformIO envs got the gen1 motor pin map: `MOTOR1_DIR`
  5, `MOTOR1_BRAKE` 7, `MOTOR2_DIR` 9 and `MOTOR2_BRAKE` 11 instead of 7, 8,
  11 and 12. The `gen*` envs all set the flag and are unaffected;
  `nano_base` and `nanoevery_base` now fail to build, as they should.
  Firmware Build checks that a build without the flag is rejected.

- **The Docs Pipeline runs again.** `hardware/.history` was committed as a
  gitlink (mode `160000`) with no `.gitmodules` entry, so `actions/checkout`
  failed with `fatal: No url found for submodule path 'hardware/.history'`
  and all three KiBot jobs — Fab, ERC and DRC — died before running, taking
  the index and Pages deploy with them. The directory is KiCad 10's own
  Local History: KiCad runs `git_repository_init` on `<project>/.history`,
  so committing it records a gitlink to a repository this one knows nothing
  about. It is recreated on every project open, on every machine, which is
  why the ignore rule matters rather than a one-time cleanup.

- **Corrected the G1 pin map in `docs/hardware-revisions.md`.** D8 and D12
  were listed as unused; G1 routes `/THRM2` to D8 and `/THRM1` to D12, on
  Nano pads 11 and 15. D13 is the unused one. The whole table has since been
  regenerated from the board files. No firmware impact — the thermal flags
  are not read anywhere in `firmware/`.

- **The status LED no longer drives motor 1's direction line on gen1** (#15).
  `LED_PIN` sits in the shared "General BREAD" block and is inherited by every
  slice whether or not that board populates an LED — `Slice_RLHT` carries the
  identical line. Gen1 DCMT boards do not populate it, and gen1 additionally maps
  `MOTOR1_DIR` to the same MCU pin (5), so FastLED's NeoPixel bit-banging wrote
  onto motor 1's direction line. Motor 1 is the sample pump on `dcmt0` and a
  dosing pump on `dcmt1`; the impeller is motor 2 and is unaffected.

  `Slice_RLHT` encoded the same fact as `RLHT_HAS_STATUS_LED` when the gen1/gen2
  split was done (2026-03-09); DCMT's split landed the same day without it. This
  adds the mirror-image `DCMT_HAS_STATUS_LED`.

  The worst case was the e-stop path rather than boot. `LMD18200::brake()` never
  touches DIR and is idempotent, and a held e-stop or watchdog trip calls only
  `brake()` — so a direction bit scrambled by `FastLED.show()` during an e-stop
  **persisted until the next `write()`**, rather than being corrected on the next
  control cycle. (At boot the LED write is overwritten microseconds later by
  `motor1Driver.begin()`/`write(0)`, so the boot case was benign.)

  `LED_PIN` itself is now defined only on boards that have the LED, so a future
  call site that reaches for it on gen1 is a build failure rather than a silent
  repeat of this bug.

  **Gen1 boards no longer have a local e-stop indicator.** The red/green LED was
  the only unconditional at-the-bench signal; `SLICE_DEBUG` serial output is
  compiled out by default. E-stop state remains readable over the bus via
  `reply_get_state`.

### Added

- Added a curated root changelog derived from the full repository and history review.

- **An explicit clear for a latched watchdog trip** (#26). The firmware
  handles `BREAD_OP_CLEAR_WATCHDOG_TRIP` (`0x7C`, empty payload), which
  clears the trip and nothing else: the timeout, the armed state and the
  trip count are unchanged. A frame with a non-empty payload is ignored
  and the trip stays set. `GET_CAPS` advertises
  `DCMT_CAP_CLEAR_WATCHDOG_TRIP` (bit 6) beside `DCMT_CAP_CMD_WATCHDOG`,
  so a controller can tell this firmware from one where `SET_WATCHDOG`
  still clears. The serial console gains the matching `WDCLEAR` command;
  `firmware/README.md` describes both.

### Changed

- **A watchdog trip latches until an operator clears it** (#26, supersedes
  #14). A trip used to be cleared by any valid command frame, by every
  `SET_WATCHDOG`, and by any line on the serial console. The controller's
  e-stop ladder drives its safe state as ordinary command frames, so
  pressing e-stop on a tripped board cleared the trip and the
  `OPEN_LOOP` `write(0)` that followed released the brake the watchdog had
  engaged (anolishq/anolis#261). Now only `BREAD_OP_CLEAR_WATCHDOG_TRIP`,
  the serial `WDCLEAR` command or a reboot clears it. Command frames,
  reply builds and serial input (including `READ`) still refresh
  liveness, so a returning master does not cause a fresh trip.
  `SET_WATCHDOG` and serial `WDOG=<ms>` set the timeout (`0` disarms) and
  refresh liveness without clearing, so re-arming is safe while tripped;
  disarming does not release a held trip either.

- **Clearing a watchdog trip resumes nothing** (#26). A trip now also sets
  both brake flags, alongside zeroing the PWM and speed setpoints, and
  keeps both position setpoints at the encoder positions for as long as it
  is held, so they follow a shaft that coasts after the (dynamic) brake
  engages. `GET_STATE` after a trip shows both brakes engaged and, in
  closed-loop position, the setpoint at the position where the shaft
  stopped. While a trip is
  held, `SET_OPEN_LOOP`, `SET_SETPOINT`, `SET_MODE` and a `SET_BRAKE` that
  would release a brake are ignored, as are the serial `MODE=`, `M1PWM=`,
  `M2PWM=`, `M1POS=`, `M2POS=`, `M1SPEED=`, `M2SPEED=`, `BRAKE1=0` and
  `BRAKE2=0`; engaging a brake, PID tuning and the watchdog commands still
  work. Previously a clear released the hold into the stored state: a
  closed-loop position trip mid-move finished the move after the clear,
  and commands sent during the hold took effect on it. To resume after a
  trip: clear it, release the brakes with `SET_BRAKE(0, 0)` (the motors
  then hold position, coast at PWM 0 or stay stopped, by mode), then send
  setpoints and then the mode. Closed-loop position is limited to encoder
  counts within ±32767 (positions are `int16` on the wire): beyond that the
  setpoint a trip writes is clamped, and a brake release in position mode
  drives toward the clamp value.

- **SET payloads are unpacked and the `GET_STATE` reply is packed with the
  shared contracts codec** (#28). Each SET handler reads its payload with
  the generated `dcmt_*_unpack()` from `bread/dcmt_ops.h` instead of
  reading at hand-written offsets, and `GET_STATE` fills a `dcmt_state_t`
  and packs it with `dcmt_state_pack()`. Handler behaviour is unchanged,
  and so are the bytes on the wire: a short payload is still ignored
  whole, trailing bytes are still accepted, and every `GET_STATE` frame
  is byte-identical. `SET_WATCHDOG` keeps its direct `u16` read, since the
  contracts declare no payload layout for it.

- **Requires CRUMBS `0.14.0` and `bread-crumbs-contracts` `0.6.0`**
  (`platformio.ini`: `^0.14.0`, `^0.6.0`; previously `^0.12.4` and
  `^0.4.5`). The codec and the clear-trip op first ship in contracts
  0.6.0, which needs CRUMBS 0.14. The version reply now reports CRUMBS
  `1400` instead of `1205`. Until contracts 0.6.0 is on the PlatformIO
  registry, the Firmware Build workflow cannot resolve it and fails.

- **Archived board directories now name their generation**:
  `archive/hw_archive/g1-2021-06-08-mtu/` and
  `archive/hw_archive/g2-2024-02-13-finn/`. The dates are the boards' own;
  the G2 one is marked on the JLC silkscreen. Directory names were the only
  record of which archived project was which generation, and they did not
  say, which is what made a G1 board in service look like the board in
  `hardware/`.

- **Removed the redundant second G1 archive** (`archive/hw_archive/2023-12-13/`).
  Converting both projects to a common format showed it was a KiCad 6
  re-save rather than a second fabrication run: identical pad-to-net map
  (112 pads), identical copper geometry (198 tracks, arcs and vias) and a
  byte-identical exported netlist. Recoverable from git history.

- Updated active firmware metadata to reference CRUMBS `0.12.4` and
  `bread-crumbs-contracts` `0.4.3`.

### Fixed

- Fixed intermittent CRUMBS query failures (all-`0xFF` non-responses and
  CRC-corrupt replies, ~1-47% of reads from a Raspberry Pi master) caused by
  the whole-struct interrupt-masked snapshot in `motorControlLogic()`
  introduced by the 2026-05-12 shared-state hardening. The ~72-byte copy
  masked interrupts for ~20-36 µs every loop iteration, delaying TWI ISR
  entry at the SLA+R boundary; the resulting clock stretch is mishandled by
  the Pi's I2C controller. The snapshot now copies only the scalar control
  inputs in a short window, with PID tunings fetched separately only in
  closed-loop modes. Verified on hardware: 0/1050 failed queries versus
  26/1050 on a same-bus stock control board. (#3)

## [2026-05-12] Firmware Runtime Hardening

### Added

- Added a 1 second AVR watchdog to the active PlatformIO firmware.

### Changed

- Reworked shared state access so firmware snapshots and commits are protected with interrupt guards.
- Replaced Arduino `String`-based serial command parsing with a fixed static command buffer.

### Fixed

- Fixed serial command trimming so empty strings are handled safely.
- Added portability fixes for megaAVR/Nano Every targets.
- Reduced runtime heap-fragmentation risk in serial command handling.

## [2026-04-01 to 2026-04-20] Dependency And Organization Cleanup

### Changed

- Bumped active firmware dependencies to CRUMBS `0.12.0` and `bread-crumbs-contracts` `0.4.1`.
- Updated repository, docs, and workflow references from `FEASTorg` casing to `feastorg`.
- Refreshed generated KiBot documentation output after the organization rename.

## [2026-03-08 to 2026-03-18] PlatformIO Firmware Modernization

### Added

- Added active PlatformIO build environments for `gen1_nano`, `gen2_nano`, `gen1_nanoevery`, and `gen2_nanoevery`.
- Added Nano Every support with board-dependent speed-loop defaults.
- Added optional closed-loop speed support through `DCMotorTacho` for capable builds.
- Added closed-loop position support through `DCMotorServo`.
- Added bitwise capability replies for baseline, closed-position, PID tuning, and optional closed-speed support.
- Added build-flag controlled I2C address selection.
- Added build-flag controlled CRUMBS/debug output.
- Added archive preservation for the former Arduino and PlatformIO firmware generations.
- Added `.gitattributes` for cross-platform file normalization.

### Changed

- Converted active firmware to newer CRUMBS and published BREAD/DCMT contracts.
- Moved active firmware away from vendored CRUMBS and LMD18200 code toward published package dependencies.
- Separated hardware generation, MCU target/profile, control capability, and I2C address selection.
- Made setpoints and PID tunings preloadable independent of the active control mode.
- Made module version ownership come from the published contract rather than a duplicate local definition.
- Reworked CRUMBS state replies to use a fixed payload layout across modes.
- Reorganized active and archived firmware directories.

### Fixed

- Restored proper closed-loop position behavior through the DCMotorServo backend.
- Improved e-stop handling with debounce and internal pull-up input behavior.
- Prevented repeated PID reapplication when tuning values have not changed.
- Removed setpoint gating that prevented controllers from preloading values.
- Added explicit invalid-data sentinels for unsupported or inactive state fields.
- Inset encoder range reporting to avoid false sentinel-value collisions.
- Fixed servo function declaration ordering.
- Reduced serial string-handling fragility.

## [2026-01-22 to 2026-02-01] Legacy Firmware Organization And Template Review

### Added

- Added older generation firmware scripts for historical context.

### Changed

- Reorganized firmware layout before the March 2026 active firmware rewrite.
- Reviewed and revised the repo against the current project template and KMLib-era conventions.
- Refreshed generated KiBot index and board render outputs through CI reruns.

## [2025-10-15 to 2025-10-22] Firmware Versioning And Split

### Added

- Added explicit firmware versioning.
- Added changelog files for generation-specific Arduino firmware snapshots.

### Changed

- Updated firmware for different board revisions.
- Updated uploaded/default address tracking.
- Renamed firmware folders/files to better match hardware revisions.
- Split firmware organization into Arduino and PlatformIO tracks.

## [2025-09-05 to 2025-09-24] Docs, KiBot, And GitHub Pages Automation

### Added

- Added GitHub Actions automation to build KiBot outputs and publish them to GitHub Pages.
- Added a docs site structure with index, component sourcing, architecture, testing, changelog, TODO, and KiBot output pages.
- Added KiBot output indexing for generated artifacts.
- Added top and bottom PCB render assets for the docs site.
- Added interactive HTML BOM publishing.
- Added KiBot 3D model caching and retry behavior for more reliable CI runs.

### Changed

- Switched docs to Just the Docs/Jekyll configuration.
- Moved KiBot site configuration under `docs/kibot/`.
- Centralized hardware/docs publishing through reusable infrastructure workflows, first under `slice-infra` and then under `bread-infra`.
- Renamed workflow roles toward the current `docs-pipeline` and `publish-kibot` flow.
- Moved component sourcing notes into their own document.

### Fixed

- Fixed Pages deployment ordering so published pages align with the generated KiBot index commit.
- Fixed artifact download, staging, push/rebase, and generated-index behavior across the docs pipeline.
- Fixed Jekyll/front matter issues that affected navigation and page rendering.
- Fixed iBoM and artifact glob handling so all matching KiBot outputs are published.
- Fixed PCB render generation, including true bottom-view rendering.
- Removed brittle yq handling in favor of native Python parsing in the automation path.
- Cleaned up temporary debug and generated-index workflow churn after the pipeline stabilized.

## [2025-05-06 to 2025-05-19] Hardware Revision And First KiBot Workflow

### Added

- Added the main current KiCad hardware source under `hardware/`.
- Added `motor_driver_lmd18500.kicad_sch` for the motor driver sheet.
- Added KiBot configuration for schematic PDF, PCB PDF, BOM, iBoM, Gerbers, drill files, position files, and board renders.
- Added a hardware Makefile with KiBot targets for ERC, DRC, schematic fabrication output, and PCB fabrication output.
- Added early GitHub Actions workflow support for KiBot runs.
- Added notes for alternative future motor-driver parts.

### Changed

- Consolidated newer hardware work from temporary/new folders into the primary `hardware/` directory.
- Moved historical hardware snapshots into archive locations.
- Updated the PCB around electrolytic capacitance, filled zones, thermal/tab layout, and 12 V routing constraints.
- Moved the KiBot config under `hardware/`.

### Fixed

- Corrected initial KiBot workflow naming, paths, root references, Makefile location, and config placement.

## [2025-02-20 to 2025-04-19] Hardware Archive And Firmware Control Expansion

### Added

- Added historical PCB snapshots from 2021 and 2023.
- Added braking support to the firmware lineage.
- Added newer DCMT firmware sketches and preserved older sketches under legacy paths.
- Added LMD18200 library usage to the firmware.
- Added DCMT-specific request/message handlers, serial commands, and serial output helpers.
- Added early position and speed controller support.
- Added a new hardware design branch before it was later consolidated into the main hardware folder.

### Changed

- Reorganized firmware into active and legacy sketch directories.
- Renamed RLHT-oriented handler naming to DCMT-specific naming.
- Evolved firmware from basic motor output toward position/speed control behavior.

### Fixed

- Removed temporary KiCad autosave and lock artifacts that were introduced during early hardware editing.

## [2024-05-23 to 2024-09-10] Project Foundation

### Added

- Added the initial KiCad hardware project for the DC Motor Driver IC Carrier Slice.
- Added the initial license, `.gitignore`, README, BOM material, and generated fabrication outputs.
- Added `BOM_DCMT_R1.ods` as the early BOM artifact.
- Added the first firmware seed sketch under `firmware/`.

### Changed

- Refreshed the initial KiCad board and schematic after the first repository seed.
- Simplified the README as the repo shifted from hardware-only scaffolding toward a combined hardware/firmware project.
