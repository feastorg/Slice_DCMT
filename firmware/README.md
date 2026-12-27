# DCMT Firmware Profiles

This firmware separates three concerns:

1. Hardware generation (`DCMT_HW_GEN`)
- selects pin/electrical mapping only.

2. MCU performance profile
- derived from board target by default.
- classic Nano (AVR): speed loop disabled by default.
- Nano Every (megaAVR): speed loop enabled by default.

3. I2C address (`I2C_ADR`)
- independent from generation and board.
- override with `-DI2C_ADR=<addr>`.

4. What each encoder header carries (`DCMT_PORT1_INPUT`, `DCMT_PORT2_INPUT`)
- `DCMT_INPUT_ENCODER` (the default): a quadrature encoder.
- `DCMT_INPUT_NONE`: nothing; no Encoder is built on that port's pins and
  the motor's position reads 0. That 0 is not a position: GET_CAPS leaves
  that motor's `DCMT_CAP_ENCODER_M1`/`M2` bit clear (bread-crumbs-contracts#87),
  which is what says it means nothing.
- `DCMT_INPUT_ANALOG`: no Encoder either, and the port's two pins are read
  as analog inputs, reported by GET_INPUTS (see Analog Inputs). The motor's
  position reads 0, as with `NONE`.
- port 1 is motor 1, port 2 motor 2. Closed loop is built only when both
  ports carry an encoder, since one mode applies to both motors.

5. Encoder direction (`DCMT_PORT1_ENCODER_INVERT`, `DCMT_PORT2_ENCODER_INVERT`)
- 0 (the default) or 1. 1 swaps the two pins handed to that port's
  Encoder, so its count runs the other way. That's the same as swapping the
  A and B wires at the header. Use it when a motor's harness counts against
  its drive (+PWM reads as negative RPM in an open-loop sweep); closed loop
  runs away on the reversed sign.
- Only on a port built `DCMT_INPUT_ENCODER`; anything else is a build error.
- A build with either set says so: `ENC1: inverted` or `ENC2: inverted` on
  serial at boot, and `ENC1:INV` or `ENC2:INV` at the end of each `READ`
  line. Nothing is reported over I2C (bread-crumbs-contracts#83).
- Example: `PLATFORMIO_BUILD_FLAGS=-DDCMT_PORT1_ENCODER_INVERT=1 pio run -e gen1_nano`.

## Environment Matrix

**Do not load a `gen1` or `gen2` build onto a G3 board.** Its pins are other
ones, and its `brake()` lets a G3 motor coast. For the first power-up of a G3 board
there is a sketch of its own, [`g3-bench/`](g3-bench/).

- `gen1_nano`
- `gen2_nano`
- `gen1_nanoevery`
- `gen2_nanoevery`

These support:

- open-loop
- closed-loop position

Speed closed-loop is controlled by `DCMT_ENABLE_SPEED_LOOP`.
Default behavior is board-dependent (see above), and can be overridden via build flag.

Each has a `_noenc` twin for motors without encoders (`gen1_nano_noenc`,
`gen2_nano_noenc`, `gen1_nanoevery_noenc`, `gen2_nanoevery_noenc`): both
ports `DCMT_INPUT_NONE`, open loop only. Flash these to a board whose
motors have no encoders, so it doesn't advertise closed loop it can't run.
The closed-loop modes, setpoints and gains are refused
`BREAD_REFUSE_NOT_BUILT` over I2C; over serial, `MODE=POS`, `M1POS=`,
`M2POS=` and `PIDPOS=` don't exist, as the speed commands don't on a build
without the speed loop.

Each motor has its own control mode (module major 5,
bread-crumbs-contracts#88). A motor can run closed loop only when its port is built as
an encoder, so on a board with one encoder that motor runs closed loop while
the other stays open loop. `gen1_nano_m1enc_speed` is that build on a classic
Nano: port 1 an encoder with the speed loop, port 2 empty. A closed mode for
a motor without an encoder is refused `BREAD_REFUSE_NOT_BUILT` and changes
neither motor. Over serial, `MODE=<m>` sets both motors and
`MODE=<m1>,<m2>` each, for example `MODE=SPEED,OPEN`.

The `_speed` envs (`gen1_nano_speed`, `gen2_nano_speed`) build the speed
loop on a classic Nano, which leaves it out by default. A classic Nano polls
its encoders rather than counting them in interrupts, so in speed mode it
keeps its counts only up to an encoder rate set by the loop's pass time.
The limit is in encoder counts per second at the encoder, so a motor's
gearbox and counts per output turn decide what output speed that is. On the
2026-11-29 bench it read within 1-2 % at about 4200 counts/s and about 5 %
low at 4900 (`docs/bench/2026-11-29-gen1-nano-speed-loop.md`, which names
the motor). A Nano Every counts in pin interrupts and has no such limit.

The speed loop drives up to `DCMT_SPEED_MAX_PWM` (default 255); position
moves keep `DCMT_SERVO_MAX_PWM` (default 150). Both apply per mode: entering
speed mode sets the motors' limit to the first, any other mode to the second.

The `_analog1` envs (`gen1_nano_analog1`, `gen2_nano_analog1`,
`gen1_nanoevery_analog1`, `gen2_nanoevery_analog1`) set port 1
`DCMT_INPUT_ANALOG` and port 2 `DCMT_INPUT_NONE`, for a board that reads an
analog sensor on port 1, such as the turbidity sensor of #106. They are
open loop only, with the `_noenc` refusals and serial commands, and
GET_CAPS adds `DCMT_CAP_INPUTS`. Other mixes come from the build flags.

## Analog Inputs (`GET_INPUTS`)

A port built `DCMT_INPUT_ANALOG` reads both of its pins: port 1
`MOTOR1_ENCODER_PIN1`/`PIN2` (A2/A3) as `p1a`/`p1b`, port 2
`MOTOR2_ENCODER_PIN1`/`PIN2` (A0/A1) as `p2a`/`p2b`. Which header
terminal reaches which pin is in `docs/hardware-revisions.md`.

- **Reader** (`src/analog_inputs.cpp`): one `analogRead()` per `loop()`
  pass, round-robin over the analog pins, with no interrupts masked during
  the conversion. Each pin's 16 reads are averaged, rounded to the nearest
  count, into one published value, so a value refreshes every 16 x (analog
  pins) passes: 32 on the `_analog1` envs.
- **Reference:** the Nano Every calls `analogReference(VDD)` at setup, since
  the megaAVR core's `DEFAULT` is `INTERNAL0V55` (its `init()` already
  selects VDD; the call makes it this firmware's choice rather than the
  core's). The classic Nano keeps its default, AVcc.
- **GET_INPUTS** (`DCMT_OP_GET_INPUTS`, 0x81, through SET_REPLY like
  GET_STATE), 10 bytes from bread-crumbs-contracts 0.12
  (`dcmt_inputs_pack`): `[valid:u8][bits:u8][p1a:u16][p1b:u16][p2a:u16][p2b:u16]`.
  `valid` has `DCMT_INPUT_VALID_P1A`/`P1B`/`P2A`/`P2B` (0x01/0x02/0x04/0x08),
  set once that pin's first average is published. `bits` is 10, so
  V = counts x 5 V / 1024. A pin that is not analog, or not yet averaged,
  reads 0 with its bit clear.
- Built only when a port is `ANALOG`. On other builds GET_INPUTS has no
  reply handler, so a query gets no frame back, and `DCMT_CAP_INPUTS` is
  not advertised: query it only when the flag is.

## Closed-Loop Backend

The runtime uses:

- `DCMotorServo` for closed-loop position control
- `DCMotorTacho` (DCMotorServo 2.x) for closed-loop speed control: a PI on
  PWM around a per-motor feedforward (see Speed Loop)

These defaults are a starting point for one motor, not properties of the
firmware. They come from a single bench motor: the position gains and servo
values are the archive implementation's, and the speed gains were checked
against a first-order model fitted to that motor (#90; the model lives in
the host motor tests, `firmware/test/host/motor_sim.h`). Tune them for each
motor: the gains at runtime with `SET_PID` (or serial `PIDPOS=` /
`PIDSPEED=`), the speed feedforward with `SET_SPEED_FF` (or serial
`SPEEDFF=`), and every value per build with a flag such as
`-DDCMT_SPEED_PID_KI=<ki>` (each is `#ifndef`-guarded in
`include/config_hardware.h`).

- `MOTOR1_CPR = 848`
- `MOTOR2_CPR = 848` (measured on the bench, #103)
- outer (position) PID defaults: `0.15 / 0.01 / 0.01`
- speed PI defaults: Kp `0.6` PWM per RPM, Ki `3.0` PWM per RPM-second
  (Kd `0.0`, accepted and unused)
- speed feedforward default: none (static 0, RPM per PWM 0, trim 255): a
  plain PI until a controller sends `SET_SPEED_FF`
- servo PWM skip: `15`
- servo max PWM: `150`
- servo accuracy: `10`
- tacho interval: `5 ms`
- stall timeout / minimum counts: `1000 ms` / `4` (see Stall Faults)

Speed commands/capability are only available when `DCMT_ENABLE_SPEED_LOOP=1`.

## Speed Loop

Since module major 3 (bread-crumbs-contracts 0.13.0, DCMotorServo 2.0.1). Every
speed interval (`DCMT_TACHO_INTERVAL_MS`) each motor is driven at

```text
pwm         = feedforward + trim
feedforward = sign(target) * static + target / rpm_per_pwm
trim        = Kp * error + integral, bounded to +-trim
```

with error the target RPM less the measured RPM, and the result bounded to
the servo max PWM. The integral doesn't accumulate while the trim or the
output is at its bound in the error's direction, so a held shaft banks at
most `trim` of drive and doesn't lunge on release (#89). Stall detection
(see Stall Faults) still latches a shaft held for the stall timeout.

- **Gains:** `SET_PID` with `DCMT_PID_LOOP_SPEED`, or serial
  `PIDSPEED=kp,ki,kd`. Kp is PWM per RPM of speed error and Ki PWM per
  RPM-second. Kd is accepted and stored, and unused: the loop is a PI. Gains
  from module major 2 firmware (DCMotorServo 1.x) don't carry over; they
  were in the old loop's units.
- **Feedforward:** `SET_SPEED_FF` (`DCMT_OP_SET_SPEED_FF`, advertised as
  `DCMT_CAP_SPEED_FEEDFORWARD`, bit 13, only where the speed loop is built),
  8 bytes `[static1:u8][rpm_per_pwm1:u16][trim1:u8][static2:u8][rpm_per_pwm2:u16][trim2:u8]`:
  - `static`: PWM that just starts the shaft turning, 0 to 255;
  - `rpm_per_pwm`: output RPM per PWM step above `static`, x1000 (0 to
    65.535); 0 is no speed term. The firmware converts it to the library's
    counts/s per PWM step with the motor's CPR;
  - `trim`: the bound on the PI trim, PWM; 255 is no bound. About 20 keeps
    a held shaft from banking more than that.

  Stored per motor and applied on the next speed-mode pass. A payload that
  isn't 8 bytes is refused `MALFORMED`, and a build without the speed loop
  refuses it `NOT_BUILT`; either stores nothing. Like `SET_PID`, it is a
  configuration write and is taken during a watchdog trip, e-stop or
  fault. There is no readback.
- **Serial:** `SPEEDFF=static1,rpp1,trim1,static2,rpp2,trim2`, the same six
  fields in the same order, with `rpp` in RPM per PWM step as a decimal
  (`SPEEDFF=10,1.719,20,10,1.719,20`). Only where the speed loop is built.

### Calibrating the feedforward

The values come from the motor and its load, so there are no useful
defaults. In open loop, sweep the PWM in steps (`SET_OPEN_LOOP` or
`M1PWM=`) and at each step read the steady speed from GET_STATE (or `READ`)
once it settles. Fit a line, RPM = `rpm_per_pwm` * (PWM - `static`), over
the PWMs where the shaft turns: `rpm_per_pwm` is the slope and `static`
where the line crosses 0 RPM (the intercept on the PWM axis). Err towards
less drive: a lower `static` and a higher `rpm_per_pwm`. Feedforward that
under-drives costs a little start-up time, which the trim closes, while
over-drive overshoots at start-up. If the sweep is done in both directions,
take the lower `static` and the higher `rpm_per_pwm` of the two.

In the host motor model (24.3 counts/s per PWM above a deadband of 10 PWM,
at CPR 848) that is `static` 10 and `rpm_per_pwm` 24.3 * 60 / 848 = 1.719,
and with trim 20 and the default gains 60 RPM is within 5 % 210 ms after
the command (`test_speed_baseline_90`). Not yet checked on a board.

## Capability Mapping (`GET_CAPS`)

- Level 1: baseline (open loop and brakes); the `_noenc` and `_analog1` envs
- Level 2: baseline + closed-position + PID tuning
- Level 3: Level 2 + closed-speed, with `DCMT_CAP_SPEED_FEEDFORWARD`
  (`SET_SPEED_FF`)

Controllers should gate behavior by capability flags, not by generation labels.

All levels also advertise `DCMT_CAP_CMD_WATCHDOG`,
`DCMT_CAP_CLEAR_WATCHDOG_TRIP`, `DCMT_CAP_ESTOP_HOLD`, `DCMT_CAP_REFUSES`
and `DCMT_CAP_WATCHDOG_LEASE`. Levels 2 and 3 also advertise
`DCMT_CAP_FAULTS`. Level 1's flags are `0x5E3`: its only fault is a stall,
which needs closed loop, so it doesn't advertise faults, though GET_FAULTS
(always 0) and CLEAR_FAULTS are still answered. Bit 9 is no longer set: it
was `DCMT_CAP_SETPOINT_LOOP` until module major 3.

Each motor whose header is built as an encoder sets its bit,
`DCMT_CAP_ENCODER_M1` (bit 15) or `DCMT_CAP_ENCODER_M2` (bit 16), closed loop
or not (bread-crumbs-contracts#87). A build with port 1 empty and port 2 an
encoder (`-DDCMT_PORT1_INPUT=DCMT_INPUT_NONE`) reports `0x105E3`: level 1
with motor 2's encoder only.

A build with an analog port also advertises `DCMT_CAP_INPUTS` (bit 12):
the `_analog1` envs report `0x15E3`.

## Setpoints

Since module major 4 (bread-crumbs-contracts 0.14.0, bread-crumbs-contracts#73), `SET_SETPOINT`
has one 9-byte form, `[loop:u8][target1:i32][target2:i32]`, which writes
the setpoints of `loop`: `DCMT_PID_LOOP_POSITION` (encoder counts) or
`DCMT_PID_LOOP_SPEED` (RPM), as `SET_PID` names its loop.

- Position targets are ±`DCMT_POSITION_TARGET_MAX` (2^24 − 1) counts.
  DCMotorServo computes the position error in `double`, which is a 32-bit
  float on AVR and exact only up to 2^24.
- Speed targets are ±`DCMT_SPEED_TARGET_MAX` (32767) RPM.
- A target out of range, or an undefined loop, refuses the whole frame
  `BREAD_REFUSE_UNDEFINED_VALUE`, and any other length
  `BREAD_REFUSE_MALFORMED`. Nothing is stored for either motor.

Each loop keeps its own setpoints across mode changes, so a controller can
load both before the mode. A switch to closed-loop speed requests the speed
setpoint, which only a speed-loop `SET_SETPOINT` or serial `M1SPEED=`/`M2SPEED=`
sets; a position target never becomes a speed request. `GET_SETPOINTS`
(`0x83`) reads both loops back, `[pos_sp1:i32][pos_sp2:i32][spd_sp1:i16][spd_sp2:i16]`,
including the setpoints a hold moves.

`GET_STATE` is 19 bytes,
`[mode][flags][m1_pwm][m2_pwm][pos1:i32][pos2:i32][spd1][spd2][estop_count]`.
`flags` is `DCMT_FLAG_ESTOP`, `DCMT_FLAG_BRAKE1`, `DCMT_FLAG_BRAKE2` and
`DCMT_FLAG_FAULT`, and the positions are the full encoder counts, wrapping
modulo 2^32.

## Refused Commands

A SET the firmware does not act on in full is refused with
`crumbs_refuse()`, so CRUMBS's GET_ACK reports it refused, with a reason from
bread-crumbs-contracts `bread_refuse.h`:

| Reason | When |
| --- | --- |
| `BREAD_REFUSE_MALFORMED` | the payload does not unpack; SET_MODE is not 2 bytes; SET_PID is not 13 bytes; SET_SPEED_FF is not 8 bytes; SET_SETPOINT is not 9 bytes; SET_WATCHDOG lacks its u16; CLEAR_WATCHDOG_TRIP or CLEAR_FAULTS carries a payload |
| `BREAD_REFUSE_ESTOP` | SET_OPEN_LOOP, SET_MODE or SET_SETPOINT while the hardware e-stop is held, or a SET_BRAKE that asks for a release then; this reason wins when a watchdog trip is held too |
| `BREAD_REFUSE_WATCHDOG_TRIP` | SET_OPEN_LOOP, SET_MODE or SET_SETPOINT while a trip is held, or a SET_BRAKE that asks for a release then; this reason wins over a latched fault |
| `BREAD_REFUSE_FAULT` | SET_OPEN_LOOP, SET_MODE or SET_SETPOINT while a stall fault is latched, or a SET_BRAKE that asks for a release then |
| `BREAD_REFUSE_UNDEFINED_VALUE` | a SET_MODE, SET_PID or SET_SETPOINT loop the contract does not define; a SET_SETPOINT target out of its loop's range; a SET_WATCHDOG flag other than `BREAD_WATCHDOG_FLAG_COMMANDS_ONLY`; a SET_OPEN_LOOP PWM outside `-DCMT_PWM_MAX` to `DCMT_PWM_MAX` (255) |
| `BREAD_REFUSE_NOT_BUILT` | a SET_MODE closed mode for a motor whose port is not an encoder; closed-loop speed (SET_MODE, or a SET_PID or SET_SETPOINT loop SPEED) and SET_SPEED_FF when the speed loop is not built |
| `BREAD_REFUSE_WRONG_MODE` | SET_OPEN_LOOP with a nonzero PWM for a motor in a closed mode; neither motor's PWM is applied |
| `BREAD_REFUSE_UNKNOWN_OP` | an opcode with no registered command handler, including a GET opcode sent as a command frame instead of through SET_REPLY |

A SET_BRAKE that asks for a release while tripped, e-stopped or faulted still engages
any brake it names, then refuses, and a SET_OPEN_LOOP with one PWM out of range still sets
the other motor's, then refuses. GET_STATE shows what took effect. Every valid frame
refreshes the watchdog, a refused one included.

The firmware declares its type (`DCMT_TYPE_ID`) to CRUMBS, so a frame typed
for another family is rejected before any handler runs: GET_ACK reports it
rejected with `CRUMBS_ACK_REJECT_TYPE`, and it does not refresh the
watchdog. Frames of type `0x00` are accepted. GET_ACK replies carry type
`0x02`.

## Command Watchdog

The watchdog boots disarmed (unless built with `-DDCMT_WATCHDOG_BOOT_MS=<ms>`).
Once armed, by `BREAD_OP_SET_WATCHDOG` or `WDOG=<ms>`, it trips when no I2C
command, I2C reply or serial line has arrived within the timeout. A
controller can arm it as a lease instead (`DCMT_CAP_WATCHDOG_LEASE`): a
3-byte `SET_WATCHDOG`, `[timeout_ms:u16][flags:u8]`, with
`BREAD_WATCHDOG_FLAG_COMMANDS_ONLY`. Then only `SET_OPEN_LOOP`, `SET_BRAKE`,
`SET_MODE`, `SET_SETPOINT` and `SET_WATCHDOG` refresh it; replies, other
commands and serial lines do not, so a status poller that outlives the
control path no longer keeps the motors driven. The control path re-sends
`SET_WATCHDOG` as its keepalive. The 2-byte form and serial `WDOG=` end the
lease, and a flag this firmware does not define is refused
`BREAD_REFUSE_UNDEFINED_VALUE` and arms nothing. A trip
brakes both motors and leaves no motion pending: it zeroes the PWM commands
and speed setpoints, sets both brake flags, and keeps each position
setpoint at its encoder position until that motor's brake is released or
a new setpoint for it arrives, through the clear, so it follows a shaft
that coasts or creeps after the brake engages. The mode is kept. `GET_STATE` after a trip therefore shows both brakes engaged and, in
closed-loop position, the setpoint at the position where the shaft stopped.

A trip latches. It is cleared only by:

- `BREAD_OP_CLEAR_WATCHDOG_TRIP` (`0x7C`, empty payload) over the bus; a
  frame with a non-empty payload is ignored and the trip stays set;
- the serial `WDCLEAR` command;
- a reboot.

`BREAD_OP_SET_WATCHDOG` and the serial `WDOG=<ms>` command set the timeout
(`0` disarms) and refresh liveness, but do not clear a trip. Any other bus
frame or serial line (including `READ`) refreshes liveness only, and a line
that is [too old, too long or damaged](#lines-that-do-not-count) not even that. Clearing
leaves the timeout, the armed state and the trip count as they were.

While a trip is held, commands that could make a motor move are ignored,
not stored: `SET_OPEN_LOOP`, `SET_SETPOINT`, `SET_MODE` and a `SET_BRAKE`
that would release a brake, and over serial `MODE=`, `M1PWM=`/`M2PWM=`,
`M1POS=`/`M2POS=`, `M1SPEED=`/`M2SPEED=`, `BRAKE1=0` and `BRAKE2=0`.
The I2C ones are refused with `BREAD_REFUSE_WATCHDOG_TRIP`, so GET_ACK says
so (see Refused Commands). Engaging a brake, PID and feedforward tuning (`SET_PID`, `SET_SPEED_FF`,
`PIDPOS=`, `PIDSPEED=`, `SPEEDFF=`), `SET_WATCHDOG`/`WDOG=` and `READ` still
work.

Clearing a trip resumes nothing; the brakes stay engaged and no motor
moves. To resume:

1. clear the trip (`BREAD_OP_CLEAR_WATCHDOG_TRIP` or `WDCLEAR`);
2. release the brakes (`SET_BRAKE(0, 0)`, or `BRAKE1=0` and `BRAKE2=0`).
   In closed-loop position the motors then hold the position where they
   are, in open-loop they coast at PWM 0, and in closed-loop speed they
   stay stopped. A setpoint sent before this step ends the follow and
   stands as sent, so the brake release drives to it;
3. send new commands: setpoints first, then the mode. A mode change to
   closed-loop position drives to the stored position setpoint, and one to
   closed-loop speed runs at the stored speed setpoint (0 after a hold, until
   a speed-loop `SET_SETPOINT` sets one).

Positions are 32-bit since module major 4, so a hold past ±32767 counts
holds where the shaft is; under major 3 the stored setpoint was clamped to
±32767 and a brake release drove the motor toward the clamp. A position
target is still limited to ±(2^24 − 1) counts, so once an encoder count is
past that, position mode cannot reach the shaft until the board resets;
keep position-mode travel inside it.

Serial commands (115200 baud, newline-terminated; [Serial Console](#serial-console)
has `OFF`):

- `WDOG=<ms>` - arm with that timeout, or disarm with `0`
- `WDCLEAR` - clear a latched trip
- `FAULTCLEAR` - clear latched stall faults (see Stall Faults)
- `READ` - print state, ending `WDOG:<timeout|off>, WDTRIP:<tripped>/<trip count>, FAULT:0x<bits>`

## Serial Console

115200 baud, one command per line, ended with LF or CR LF. An unknown command
prints the list of commands. The sections above and below describe each.

### Stopping both motors

**Send `OFF`.** It does at once what an e-stop press does, in every mode: both
motors brake, the PWM commands and speed setpoints go to 0, both brake flags are
set, and the position setpoints follow the encoders until the brakes are
released. It answers `Both motors off`. The modes and gains stay, and nothing is
latched. Without a new command nothing moves, also when the brakes are released.
**But `OFF` does not hold off an I2C controller.** Its next setpoints are stored
and run as soon as a brake is released, and its own `SET_BRAKE` releases the
brakes. To keep the motors off, stop the controller too, or press the e-stop.
`OFF` during a hold does not end it.

`OFF` may be in lower case, and it takes no motor number: `OFF 1` is no command.
It counts

- **however old the line is,** also when an I2C command has come since;
- **at the end of any line,** also behind half a cut line, in one that is too
  long or one with a zero byte. So `MODE=OFF` brakes both motors too. With
  anything but spaces behind it, it is no `OFF`;
- **while input is dropped** after a full receive buffer;
- **without its line end,** 5 s after the last byte, or when the drop after a
  full buffer ends.

`BRAKE1=1`, `M1PWM=0` and a setpoint of 0 are no `OFF`: they count only in a
whole, new line. If the reply to an `OFF` does not come, send it again.

### Lines that do not count

- **Too long, or damaged:** a line over 63 characters or with a zero byte
  answers `ERR: line too long`.
- **Cut:** a line that stops for 5 s before its end is dropped, with
  `ERR: line cut, send it again`. A new line that comes sooner joins the cut
  one, and the two are refused.
- **Old:** a line begun before an e-stop, a watchdog trip or a motor fault began
  or ended answers `ERR: STALE, send it again`. During the hold, a command that
  could move a motor says instead which hold it is. Lines right behind a serial
  `WDCLEAR` or `FAULTCLEAR` do count; those from before an I2C clear do not.
- **After a full receive buffer:** the buffer holds 63 bytes. When it has been
  full, bytes are lost, and what is left can join up into a command that was
  never sent. So both motors stop as with `OFF`, the board prints
  `ERR: OVERRUN, motors off`, and it drops input until the line has been idle for
  100 ms. If the buffer fills up again meanwhile, the motors stop again without a
  new message. I2C commands count all along.

**Wait for each reply before the next line.** The board takes one line per loop
pass and reads nothing while it prints, nor in the first second after a reset, so
more than 62 bytes sent ahead of it stop the motors. That includes motors that a
controller drives over I2C. It is not told, but `GET_STATE` shows both brakes
engaged.

## Hardware E-stop

The e-stop input is D2 with the internal pull-up; a press pulls it LOW. The
firmware samples it on every loop pass and through the 1 s boot wait. The
first LOW sample asserts the e-stop, and release needs the line HIGH for
25 ms without a LOW sample in between, so a chattering line stays stopped.
A LOW glitch that a loop pass samples, such as driver noise on an
unpressed line, asserts the e-stop too.

A press holds the way a watchdog trip does (`DCMT_CAP_ESTOP_HOLD`): both
motors brake, the PWM commands and speed setpoints go to 0, both brake
flags are set, and each position setpoint follows its encoder until that
motor's brake is released or a new setpoint for it arrives. While the
e-stop is held, the I2C commands the watchdog section lists are refused
with `BREAD_REFUSE_ESTOP`, which wins when a trip is held too, and the
serial ones are ignored with a message. `GET_STATE` shows `DCMT_FLAG_ESTOP` and
the shafts' positions, and `estop_count` counts the press.

Releasing the e-stop moves nothing. Resume as after a cleared trip: release
the brakes, then send setpoints, then the mode.

The firmware hold is the only stop on gen1 boards, which have no hardware
cut of motor power on the e-stop line. Check a later board's schematic
before relying on a hardware cut; where one exists, the firmware hold
keeps the motors from running stored commands when that power returns.
An e-stop that cuts the supply instead
reboots the slice into open loop at PWM 0; power the Nano from the switched
supply too, since a Nano kept alive over USB sees no stop and runs its
stored commands when motor power returns. bread-crumbs-contracts
`docs/controller-compatibility.md` covers both wirings.

## Stall Faults

In closed loop (position or speed), a motor driven for
`DCMT_STALL_TIMEOUT_MS` (1000 ms) without its encoder moving
`DCMT_STALL_MIN_COUNTS` (4) counts latches a stall fault (#64):
`DCMT_FAULT_M1_STALL` or `DCMT_FAULT_M2_STALL`. DCMotorServo's stall
detection does the check, so a motor at rest inside the servo's deadband,
which is not driven, never latches. Open loop is not checked, so a `_noenc`
build, which has only open loop, never latches a fault and doesn't
advertise `DCMT_CAP_FAULTS`. Both values are build flags and starting points, not
measurements; stall detection has not been checked on the bench yet.

A fault holds the way a watchdog trip does: both motors brake, the PWM
commands and speed setpoints go to 0, both brake flags are set, each position
setpoint follows its encoder, and the mode is kept. While any fault is
latched, the I2C commands the watchdog section lists are refused with
`BREAD_REFUSE_FAULT` (an e-stop or a watchdog trip, when held too, reports
its own reason), and the serial ones are ignored with a message.

`BREAD_OP_GET_FAULTS` (`0x7A`) replies `[faults:u8]`, the `DCMT_FAULT_*`
bits, and GET_STATE sets `DCMT_FLAG_FAULT` while one is latched. A fault is cleared only by:

- `BREAD_OP_CLEAR_FAULTS` (`0x7B`, empty payload) over the bus; a frame with
  a payload is refused `BREAD_REFUSE_MALFORMED` and the faults stay;
- the serial `FAULTCLEAR` command;
- a reboot.

Clearing resumes nothing. Resume as after a cleared trip: release the brakes,
then send setpoints, then the mode. A shaft that is still blocked latches
again once it has been driven for the timeout.

GET_CAPS advertises `DCMT_CAP_FAULTS` on the builds with closed loop.

## References

- Arduino Nano: https://store.arduino.cc/products/arduino-nano
- Arduino Nano Every: https://store.arduino.cc/products/nano-every
- Nano Every docs: https://docs.arduino.cc/hardware/nano-every
