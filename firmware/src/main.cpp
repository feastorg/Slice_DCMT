// src/main.cpp
/**
 * @file main.cpp
 * @brief DCMT firmware (PlatformIO) for the BREAD system.
 */

#include <Arduino.h>
#include <crumbs.h>
#include <crumbs_arduino.h>
#include <LMD18200.h>
#include "config.h"
#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER || DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
#include <Encoder.h>
#endif
#include "config_hardware.h"
#include "globals.h"
#if DCMT_HAS_ANALOG_INPUTS
#include "analog_inputs.h"
#endif
#include <DCMotorServo.h>
#if DCMT_ENABLE_SPEED_LOOP
#include <DCMotorTacho.h>
#endif
#include <bread/dcmt_ops.h>
#include <math.h>
#if DCMT_HAS_STATUS_LED
#include <bsc_status_led.h>
#endif

// Watchdog
#if defined(__AVR__) || defined(ARDUINO_ARCH_MEGAAVR)
#include <avr/wdt.h>
#endif

// ---- CRUMBS context ----
static crumbs_context_t ctx;

// ---- Global flags/objects ----
#if DCMT_HAS_STATUS_LED
#if LED_PIN != 5
#error "bread-slice-core's status LED driver writes D5"
#endif
static bsc::StatusLed statusLed;
#endif

// Active LOW with the internal pull-up; release after 25 ms high.
bsc::EStop estopInput(ESTOP);
bsc::CommandWatchdog commandWatchdog;
volatile uint8_t holdResyncMask = 0;
volatile uint8_t motorFaults = 0;
volatile bool watchdogCommandsOnly = false;

void livenessStamp()
{
    if (!watchdogCommandsOnly)
        commandWatchdog.stamp(millis());
}
volatile int16_t motor1AppliedPWM = 0;
volatile int16_t motor2AppliedPWM = 0;

// Motor drivers
LMD18200 motor1Driver(MOTOR1_PWM_PIN, MOTOR1_DIR_PIN, MOTOR1_BRAKE_PIN, MOTOR1_CSENSE_PIN);
LMD18200 motor2Driver(MOTOR2_PWM_PIN, MOTOR2_DIR_PIN, MOTOR2_BRAKE_PIN, MOTOR2_CSENSE_PIN);

// Encoders. A port built as DCMT_INPUT_NONE or DCMT_INPUT_ANALOG constructs
// none: the Encoder constructor claims the pins (pull-ups, and interrupts on
// the Nano Every) at static initialisation and has no way to release them.
// DCMT_PORTn_ENCODER_INVERT swaps the pins, reversing the count (#124).
#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
#if DCMT_PORT1_ENCODER_INVERT
Encoder motor1Encoder(MOTOR1_ENCODER_PIN2, MOTOR1_ENCODER_PIN1);
#else
Encoder motor1Encoder(MOTOR1_ENCODER_PIN1, MOTOR1_ENCODER_PIN2);
#endif
#endif
#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
#if DCMT_PORT2_ENCODER_INVERT
Encoder motor2Encoder(MOTOR2_ENCODER_PIN2, MOTOR2_ENCODER_PIN1);
#else
Encoder motor2Encoder(MOTOR2_ENCODER_PIN1, MOTOR2_ENCODER_PIN2);
#endif
#endif

// Shared state
DCMT_SLICE slice;
Timing timing = {0};
volatile uint8_t tuningsGen = 0;

static ControlModes appliedMode1 = OPEN_LOOP;
static ControlModes appliedMode2 = OPEN_LOOP;

static PIDTunings appliedPosPid1;
static PIDTunings appliedPosPid2;
static bool positionPidApplied = false;

#if DCMT_ENABLE_SPEED_LOOP
static PIDTunings appliedSpeedPid1;
static PIDTunings appliedSpeedPid2;
static bool speedPidApplied = false;
static SpeedFeedforward appliedSpeedFf1;
static SpeedFeedforward appliedSpeedFf2;
static bool speedFfApplied = false;
#endif

#if DCMT_HAS_POSITION_LOOP
// The loop's copies of the tunings, refreshed in a masked window only when a
// writer has bumped tuningsGen.
static uint8_t tuningsSeen;
static bool tuningsCached = false;
static PIDTunings cachedPosPid1;
static PIDTunings cachedPosPid2;
#if DCMT_ENABLE_SPEED_LOOP
static PIDTunings cachedSpeedPid1;
static PIDTunings cachedSpeedPid2;
static SpeedFeedforward cachedSpeedFf1;
static SpeedFeedforward cachedSpeedFf2;
#endif

static void refresh_tunings_cache()
{
    if (tuningsCached && tuningsGen == tuningsSeen)
        return;
    noInterrupts();
    tuningsSeen = tuningsGen;
    cachedPosPid1 = slice.posPid1;
    cachedPosPid2 = slice.posPid2;
#if DCMT_ENABLE_SPEED_LOOP
    cachedSpeedPid1 = slice.speedPid1;
    cachedSpeedPid2 = slice.speedPid2;
    cachedSpeedFf1 = slice.speedFf1;
    cachedSpeedFf2 = slice.speedFf2;
#endif
    interrupts();
    tuningsCached = true;
}
#endif

static int16_t clamp_pwm(long v)
{
    if (v < -255)
        return -255;
    if (v > 255)
        return 255;
    return static_cast<int16_t>(v);
}

#if DCMT_ENABLE_SPEED_LOOP
// The tacho's RPM into GET_STATE's i16 speed, -32768 being its sentinel.
// Positions are 32-bit since module major 4 and are not clamped (bread-crumbs-contracts#73).
static int16_t clamp_i16(long v)
{
    if (v < -32767)
        return -32767;
    if (v > 32767)
        return 32767;
    return static_cast<int16_t>(v);
}
#endif

static bool pid_tunings_equal(const PIDTunings &a, const PIDTunings &b)
{
    const float eps = 0.0001f;
    return fabsf(a.kp - b.kp) < eps &&
           fabsf(a.ki - b.ki) < eps &&
           fabsf(a.kd - b.kd) < eps;
}

// ---- Motor output ----
// Every write and brake goes through these, so motorNAppliedPWM is the PWM
// each motor is driven at (GET_STATE m1_pwm/m2_pwm, #61): the clamped write,
// or 0 when braked. DCMotorServo calls them too. None is called inside a
// masked window, so the record masks its own.
static void record_applied(volatile int16_t &applied, int16_t pwm)
{
    noInterrupts();
    applied = pwm;
    interrupts();
}

static void motor1_write(int16_t speed)
{
    motor1Driver.write(speed);
    record_applied(motor1AppliedPWM, clamp_pwm(speed));
}

static void motor1_brake(void)
{
    motor1Driver.brake();
    record_applied(motor1AppliedPWM, 0);
}

#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
static long motor1_read_encoder(void)
{
    return motor1Encoder.read();
}

static void motor1_write_encoder(long newPosition)
{
    motor1Encoder.write(newPosition);
}
#else
// No encoder on port 1 (NONE or ANALOG): the position reads 0, as an empty
// header does.
static long motor1_read_encoder(void)
{
    return 0;
}

static void motor1_write_encoder(long)
{
}
#endif

static void motor2_write(int16_t speed)
{
    motor2Driver.write(speed);
    record_applied(motor2AppliedPWM, clamp_pwm(speed));
}

static void motor2_brake(void)
{
    motor2Driver.brake();
    record_applied(motor2AppliedPWM, 0);
}

#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
static long motor2_read_encoder(void)
{
    return motor2Encoder.read();
}

static void motor2_write_encoder(long newPosition)
{
    motor2Encoder.write(newPosition);
}
#else
// No encoder on port 2 (NONE or ANALOG): the position reads 0, as an empty
// header does.
static long motor2_read_encoder(void)
{
    return 0;
}

static void motor2_write_encoder(long)
{
}
#endif

// ---- Closed-loop backend ----
static DCMotorServo servo1(motor1_write, motor1_brake, motor1_read_encoder, motor1_write_encoder);
static DCMotorServo servo2(motor2_write, motor2_brake, motor2_read_encoder, motor2_write_encoder);

#if DCMT_ENABLE_SPEED_LOOP
static DCMotorTacho tacho1(&servo1, MOTOR1_CPR, DCMT_TACHO_INTERVAL_MS);
static DCMotorTacho tacho2(&servo2, MOTOR2_CPR, DCMT_TACHO_INTERVAL_MS);
#endif

static void stop_control_loops(void)
{
    servo1.stop();
    servo2.stop();
#if DCMT_ENABLE_SPEED_LOOP
    tacho1.stop();
    tacho2.stop();
#endif
}

static void apply_position_pid_if_needed(const DCMT_SLICE &s)
{
    if (positionPidApplied &&
        pid_tunings_equal(appliedPosPid1, s.posPid1) &&
        pid_tunings_equal(appliedPosPid2, s.posPid2))
    {
        return;
    }

    servo1.setPIDTunings(s.posPid1.kp, s.posPid1.ki, s.posPid1.kd);
    servo2.setPIDTunings(s.posPid2.kp, s.posPid2.ki, s.posPid2.kd);

    appliedPosPid1 = s.posPid1;
    appliedPosPid2 = s.posPid2;
    positionPidApplied = true;
}

#if DCMT_ENABLE_SPEED_LOOP
// The speed loop is DCMotorTacho 2.x's PI on PWM: kp PWM per RPM, ki PWM per
// RPM-second. kd is stored (SET_PID, PIDSPEED=) but not used. The library
// stops integrating while the trim or the output is at its limit, so a held
// shaft can't wind the integral up (#89).
static void apply_speed_pid_if_needed(const DCMT_SLICE &s)
{
    if (speedPidApplied &&
        pid_tunings_equal(appliedSpeedPid1, s.speedPid1) &&
        pid_tunings_equal(appliedSpeedPid2, s.speedPid2))
    {
        return;
    }

    tacho1.setPIDTunings(s.speedPid1.kp, s.speedPid1.ki);
    tacho2.setPIDTunings(s.speedPid2.kp, s.speedPid2.ki);

    appliedSpeedPid1 = s.speedPid1;
    appliedSpeedPid2 = s.speedPid2;
    speedPidApplied = true;
}

static bool speed_ff_equal(const SpeedFeedforward &a, const SpeedFeedforward &b)
{
    return a.pwmStatic == b.pwmStatic && a.rpmPerPwmX1000 == b.rpmPerPwmX1000 && a.trim == b.trim;
}

// SET_SPEED_FF carries output RPM per PWM step; DCMotorTacho takes encoder
// counts/s per PWM step, which needs the motor's CPR. 0 stays 0: no speed
// term. A trim of DCMT_SPEED_FF_TRIM_UNBOUNDED (255) is the library's own
// "no bound" default.
static void apply_speed_ff(DCMotorTacho &tacho, const SpeedFeedforward &f, double cpr)
{
    const double kv = (f.rpmPerPwmX1000 / 1000.0) * cpr / 60.0;
    tacho.setFeedforward(f.pwmStatic, kv);
    tacho.setTrimLimit(f.trim);
}

static void apply_speed_ff_if_needed(const DCMT_SLICE &s)
{
    if (speedFfApplied &&
        speed_ff_equal(appliedSpeedFf1, s.speedFf1) &&
        speed_ff_equal(appliedSpeedFf2, s.speedFf2))
    {
        return;
    }

    apply_speed_ff(tacho1, s.speedFf1, MOTOR1_CPR);
    apply_speed_ff(tacho2, s.speedFf2, MOTOR2_CPR);

    appliedSpeedFf1 = s.speedFf1;
    appliedSpeedFf2 = s.speedFf2;
    speedFfApplied = true;
}
#endif

// One motor's mode transition (module major 5): stop that motor's loops,
// give its servo the PWM cap of the new mode, and start the new loop from
// the stored setpoint. The other motor is left alone.
#if DCMT_ENABLE_SPEED_LOOP
static void apply_motor_mode(ControlModes mode, ControlModes &applied, DCMotorServo &servo, DCMotorTacho &tacho,
                             int32_t posSp, int16_t spdSp)
#else
static void apply_motor_mode(ControlModes mode, ControlModes &applied, DCMotorServo &servo, int32_t posSp)
#endif
{
    if (mode == applied)
        return;

    servo.stop();
#if DCMT_ENABLE_SPEED_LOOP
    tacho.stop();
    // The speed loop drives up to DCMT_SPEED_MAX_PWM; every other mode keeps
    // the position servo's DCMT_SERVO_MAX_PWM (#126).
    servo.setMaxPWM(mode == CLOSED_LOOP_SPEED ? DCMT_SPEED_MAX_PWM : DCMT_SERVO_MAX_PWM);
#endif

    // Preserve controller-provided setpoints across mode transitions.
    if (mode == CLOSED_LOOP_POSITION)
        servo.moveTo(posSp);
#if DCMT_ENABLE_SPEED_LOOP
    else if (mode == CLOSED_LOOP_SPEED)
        tacho.setSpeedRPM(spdSp);
#endif

    applied = mode;
}

static void apply_mode_transition(const DCMT_SLICE &s)
{
#if DCMT_ENABLE_SPEED_LOOP
    apply_motor_mode(s.mode1, appliedMode1, servo1, tacho1, s.motor1PositionSetpoint, s.motor1SpeedSetpoint);
    apply_motor_mode(s.mode2, appliedMode2, servo2, tacho2, s.motor2PositionSetpoint, s.motor2SpeedSetpoint);
#else
    apply_motor_mode(s.mode1, appliedMode1, servo1, s.motor1PositionSetpoint);
    apply_motor_mode(s.mode2, appliedMode2, servo2, s.motor2PositionSetpoint);
#endif
}

// One motor's pass in its own mode: an open-loop write, the position servo
// or the speed loop, or the brake. Returns the motor's measured speed in
// RPM, 0 outside closed-loop speed.
#if DCMT_ENABLE_SPEED_LOOP
static int16_t run_motor(ControlModes mode, bool brake, int16_t pwm, int32_t posSp, int16_t spdSp,
                         DCMotorServo &servo, DCMotorTacho &tacho, void (*write)(int16_t), void (*brakeFn)(void))
#else
static int16_t run_motor(ControlModes mode, bool brake, int16_t pwm, int32_t posSp, DCMotorServo &servo,
                         void (*write)(int16_t), void (*brakeFn)(void))
#endif
{
    if (mode == OPEN_LOOP)
    {
        if (brake)
            brakeFn();
        else
            write(clamp_pwm(pwm));
        return 0;
    }
#if DCMT_HAS_POSITION_LOOP
    if (mode == CLOSED_LOOP_POSITION)
    {
        if (brake)
        {
            servo.stop();
            brakeFn();
        }
        else
        {
            // DCMotorServo::moveTo() is idempotent for same-value calls (setpoint assign only).
            servo.moveTo(posSp);
            servo.run();
        }
        return 0;
    }
#endif
#if DCMT_ENABLE_SPEED_LOOP
    if (brake)
    {
        tacho.stop();
        brakeFn();
        return 0;
    }
    tacho.setSpeedRPM(spdSp);
    tacho.run();
    return clamp_i16((long)tacho.getMeasuredSpeedRPM());
#else
    (void)servo;
    (void)posSp;
    return 0;
#endif
}

// ---- Interrupt starvation guard (#101) ----
// On the Nano Every the bus has hung with a motor running: SCL held low by
// this board, loop() still running (the e-stop braked), but millis() frozen,
// so the command watchdog could not trip and the e-stop release never
// debounced. That fits a level-0 interrupt that keeps re-firing and starves
// every lower vector, the millis timer (TCB3) and the encoders included.
// The guard watches TCB3's interrupt flag from loop(): the millis ISR clears
// it within microseconds, so a flag still set on DCMT_STARVE_PASSES passes in
// a row means that ISR is not being served. It then records the interrupt
// and TWI state where a reset does not clear it, brakes both motors with
// interrupts off, and stops feeding the hardware watchdog, which resets the
// chip within a second. The record is printed at the next boot and by the
// serial command STARVE?.
#if defined(ARDUINO_ARCH_MEGAAVR) && defined(MILLIS_USE_TIMERB3)
#define DCMT_STARVE_GUARD 1
#ifndef DCMT_STARVE_PASSES
#define DCMT_STARVE_PASSES 50
#endif
#define DCMT_STARVE_MAGIC 0x5A17

struct StarveRecord
{
    uint16_t magic;
    uint8_t count;
    uint8_t sreg;
    uint8_t cpuintStatus;
    uint8_t twiSStatus;
    uint8_t twiSCtrlA;
    uint8_t twiMStatus;
    uint8_t tcbIntCtrl;
    uint8_t tcbIntFlags;
};
static StarveRecord starveRecord __attribute__((section(".noinit")));
static uint16_t starvePasses = 0;
static uint8_t resetFlags = 0;

static void starveGuard()
{
    if (!(TCB3.INTFLAGS & TCB_CAPT_bm))
    {
        starvePasses = 0;
        return;
    }
    if (++starvePasses < DCMT_STARVE_PASSES)
        return;

    const uint8_t sreg = SREG;
    cli();
    const uint8_t count = (starveRecord.magic == DCMT_STARVE_MAGIC) ? starveRecord.count : 0;
    starveRecord.sreg = sreg;
    starveRecord.cpuintStatus = CPUINT.STATUS;
    starveRecord.twiSStatus = TWI0.SSTATUS;
    starveRecord.twiSCtrlA = TWI0.SCTRLA;
    starveRecord.twiMStatus = TWI0.MSTATUS;
    starveRecord.tcbIntCtrl = TCB3.INTCTRL;
    starveRecord.tcbIntFlags = TCB3.INTFLAGS;
    starveRecord.count = (uint8_t)(count + 1);
    starveRecord.magic = DCMT_STARVE_MAGIC;
    // The drivers directly: motorN_brake() records the applied PWM in a
    // masked window that would turn interrupts back on.
    motor1Driver.brake();
    motor2Driver.brake();
    for (;;)
    {
        // No wdt_reset(): the hardware watchdog resets the chip.
    }
}

static void printHex(const __FlashStringHelper *name, uint8_t v)
{
    Serial.print(name);
    if (v < 0x10)
        Serial.print('0');
    Serial.print(v, HEX);
}

void printStarveRecord()
{
    if (starveRecord.magic != DCMT_STARVE_MAGIC)
    {
        Serial.println(F("STARVE: none recorded"));
        return;
    }
    Serial.print(F("STARVE: count "));
    Serial.print(starveRecord.count);
    printHex(F(" SREG 0x"), starveRecord.sreg);
    printHex(F(" CPUINT.STATUS 0x"), starveRecord.cpuintStatus);
    printHex(F(" TWI0.SSTATUS 0x"), starveRecord.twiSStatus);
    printHex(F(" TWI0.SCTRLA 0x"), starveRecord.twiSCtrlA);
    printHex(F(" TWI0.MSTATUS 0x"), starveRecord.twiMStatus);
    printHex(F(" TCB3.INTCTRL 0x"), starveRecord.tcbIntCtrl);
    printHex(F(" TCB3.INTFLAGS 0x"), starveRecord.tcbIntFlags);
    printHex(F(" RSTFR 0x"), resetFlags);
    Serial.println();
}
#else
void printStarveRecord()
{
    Serial.println(F("STARVE: not built for this MCU"));
}
#endif

void setup()
{
#if DCMT_STARVE_GUARD
    resetFlags = RSTCTRL.RSTFR;
    RSTCTRL.RSTFR = resetFlags;
#endif
    wdt_disable();
    // e-stop: no external bias resistor on current boards, so use the internal
    // pull-up. Enable it first, so it has the rest of setup to charge the
    // line before the first sample below.
    estopInput.begin();
    setupSlice();
    setupDCMT();
    // I2C is live from setupSlice(), so sample the e-stop through the boot
    // second instead of sleeping: a line held at power-up, or pressed now,
    // is asserted before loop() runs. The status LED stays blue through it;
    // loop() shows the e-stop state from its first pass. The wait restamps
    // the command watchdog when it ends, so a DCMT_WATCHDOG_BOOT_MS under a
    // second does not trip on the first pass.
    bsc::bootWait(estopInput, 1000, processEStop, &commandWatchdog);
#if DCMT_STARVE_GUARD
    if (starveRecord.magic == DCMT_STARVE_MAGIC)
        printStarveRecord();
#endif
    wdt_enable(WDTO_1S);
}

void loop()
{
#if DCMT_STARVE_GUARD
    starveGuard();
#endif
    wdt_reset();
    processEStop(estopInput.poll(millis()));
    updateStatusLed();
    watchdogLogic();
    motorControlLogic();
    checkMotorFaults();
#if DCMT_HAS_ANALOG_INPUTS
    analogInputsPoll();
#endif
    serialCommands();
    printSerialOutput();
}

// The commands that keep a commands-only lease alive: the ones that can make
// a motor move. SET_WATCHDOG, the lease's keepalive, refreshes it through
// arm() in its handler.
static bool is_actuating_op(uint8_t opcode)
{
    return opcode == DCMT_OP_SET_OPEN_LOOP || opcode == DCMT_OP_SET_BRAKE || opcode == DCMT_OP_SET_MODE ||
           opcode == DCMT_OP_SET_SETPOINT;
}

// Fires for every CRC-valid inbound command frame (SET_REPLY excluded by
// CRUMBS): any valid command proves a live master, so it stamps liveness.
//
// It deliberately does NOT clear the trip. A trip means the master went away
// while this board was driving something, and the hold engaged by
// watchdogLogic()/motorControlLogic() is a safe state. Incidental traffic
// arriving afterwards proves the master is back; it does not prove anyone
// decided it is safe to release a brake holding a load.
//
// Clearing here made the trip releasable by accident, and the accident had a
// name: the controller's e-stop ladder drives its safe state as ordinary
// command frames, so pressing e-stop on a tripped board cleared the trip, and
// the OPEN_LOOP write(0) that followed released the brake the watchdog had
// engaged. The emergency stop left the machine LESS stopped than it found it
// (anolishq/anolis#261).
//
// The trip now latches until an explicit clear: BREAD_OP_CLEAR_WATCHDOG_TRIP
// (handler_clear_watchdog_trip), the serial WDCLEAR command, or a reboot.
// SET_WATCHDOG re-arms without clearing (feastorg/Slice_DCMT#26), and
// DCMT_CAP_CLEAR_WATCHDOG_TRIP in GET_CAPS tells a controller so.
//
// Every valid frame stamps liveness, a refused one included: the watchdog
// watches for a live master, not for commands it accepts. on_message runs
// before the opcode's handler, so a frame whose opcode is not a command is
// refused here; CRUMBS cannot reject it itself, since on_message takes every
// frame.
//
// The commands are the opcodes setupSlice() registers a handler for, asked of
// the handler table itself: the contract's opcode tables also hold the GET
// opcodes, which are queries answered through SET_REPLY. A GET opcode sent as
// a command frame has no handler, so it is refused; it read APPLIED before
// (feastorg/Slice_DCMT#45). So is a command whose registration failed.
static void on_crumbs_message(crumbs_context_t *c, const crumbs_message_t *msg)
{
    if (!watchdogCommandsOnly || is_actuating_op(msg->opcode))
        commandWatchdog.stamp(millis());
    if (!crumbs_has_handler(c, msg->opcode))
        (void)crumbs_refuse(c, BREAD_REFUSE_UNKNOWN_OP);
}

// ---- Implementation (previously in .ino files) ----

void setupSlice()
{
    int rc;
    Serial.begin(115200);
#if DCMT_PORT1_ENCODER_INVERT
    Serial.println(F("ENC1: inverted (DCMT_PORT1_ENCODER_INVERT)"));
#endif
#if DCMT_PORT2_ENCODER_INVERT
    Serial.println(F("ENC2: inverted (DCMT_PORT2_ENCODER_INVERT)"));
#endif

    // CRUMBS
    crumbs_arduino_init_peripheral(&ctx, I2C_ADR);
    // CRUMBS rejects a frame typed for another family before any handler
    // runs: the families' opcodes overlap, so one misaddressed would
    // otherwise be acted on as a DCMT command. Type 0x00 still matches.
    crumbs_set_type_id(&ctx, DCMT_TYPE_ID);
    crumbs_set_callbacks(&ctx, on_crumbs_message, nullptr, nullptr);

    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_OPEN_LOOP, handler_set_open_loop, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_OPEN_LOOP"));

    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_BRAKE, handler_set_brake, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_BRAKE"));

    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_MODE, handler_set_mode, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_MODE"));

    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_SETPOINT, handler_set_setpoint, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_SETPOINT"));

    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_PID, handler_set_pid, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_PID"));

    // On every build: one without the speed loop refuses it NOT_BUILT.
    rc = crumbs_register_handler(&ctx, DCMT_OP_SET_SPEED_FF, handler_set_speed_ff, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_SET_SPEED_FF"));

    rc = crumbs_register_handler(&ctx, BREAD_OP_SET_WATCHDOG, handler_set_watchdog, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_SET_WATCHDOG"));

    rc = crumbs_register_handler(&ctx, BREAD_OP_CLEAR_WATCHDOG_TRIP, handler_clear_watchdog_trip, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_CLEAR_WATCHDOG_TRIP"));

    rc = crumbs_register_handler(&ctx, BREAD_OP_CLEAR_FAULTS, handler_clear_faults, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_CLEAR_FAULTS"));

    rc = crumbs_register_reply_handler(&ctx, 0x00, reply_version, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register version reply handler"));

    rc = crumbs_register_reply_handler(&ctx, DCMT_OP_GET_STATE, reply_get_state, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_GET_STATE reply handler"));

    rc = crumbs_register_reply_handler(&ctx, DCMT_OP_GET_SETPOINTS, reply_get_setpoints, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_GET_SETPOINTS reply handler"));

    rc = crumbs_register_reply_handler(&ctx, BREAD_OP_GET_CAPS, reply_get_caps, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_GET_CAPS reply handler"));

    rc = crumbs_register_reply_handler(&ctx, BREAD_OP_GET_WATCHDOG, reply_get_watchdog, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_GET_WATCHDOG reply handler"));

    rc = crumbs_register_reply_handler(&ctx, BREAD_OP_GET_FAULTS, reply_get_faults, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register BREAD_OP_GET_FAULTS reply handler"));

#if DCMT_HAS_ANALOG_INPUTS
    // Only when a port is analog: elsewhere GET_INPUTS has no handler, and
    // DCMT_CAP_INPUTS is not advertised.
    rc = crumbs_register_reply_handler(&ctx, DCMT_OP_GET_INPUTS, reply_get_inputs, nullptr);
    if (rc != 0)
        SLICE_DEBUG_PRINTLN(F("CRUMBS: Failed to register DCMT_OP_GET_INPUTS reply handler"));
#endif

#ifdef DCMT_WATCHDOG_BOOT_MS
    // Integration opt-in: come up armed (e.g. e-stop wirings that power-cycle
    // the board). Default builds boot disarmed.
    commandWatchdog.arm((uint16_t)DCMT_WATCHDOG_BOOT_MS, millis());
#endif

    // Status LED -- gen2 only; see config_hardware.h
#if DCMT_HAS_STATUS_LED
    statusLed.begin();
    statusLed.set(bsc::StatusLed::Boot);
#endif

    SLICE_DEBUG_PRINTLN(F("DCMT SLICE INITIALIZED"));
    SLICE_DEBUG_PRINT(F("VERSION: "));
    SLICE_DEBUG_PRINT(DCMT_MODULE_VER_MAJOR);
    SLICE_DEBUG_PRINT(F("."));
    SLICE_DEBUG_PRINT(DCMT_MODULE_VER_MINOR);
    SLICE_DEBUG_PRINT(F("."));
    SLICE_DEBUG_PRINTLN(DCMT_MODULE_VER_PATCH);
#if (DCMT_HW_GEN == 1)
    SLICE_DEBUG_PRINTLN(F("HW Profile: Gen1"));
#else
    SLICE_DEBUG_PRINTLN(F("HW Profile: Gen2"));
#endif
    SLICE_DEBUG_PRINTLN(F("Closed-loop backend: DCMotorServo"));
    SLICE_DEBUG_PRINT(F("CPR M1/M2: "));
    SLICE_DEBUG_PRINT(MOTOR1_CPR);
    SLICE_DEBUG_PRINT(F("/"));
    SLICE_DEBUG_PRINTLN(MOTOR2_CPR);
#if DCMT_ENABLE_SPEED_LOOP
    SLICE_DEBUG_PRINTLN(F("Speed Profile: Enabled"));
#else
    SLICE_DEBUG_PRINTLN(F("Speed Profile: Disabled"));
#endif
}

void setupDCMT()
{
    motor1Driver.begin();
    motor2Driver.begin();
    motor1_write(0);
    motor2_write(0);

    apply_position_pid_if_needed(slice);
    servo1.setPWMSkip(DCMT_SERVO_PWM_SKIP);
    servo2.setPWMSkip(DCMT_SERVO_PWM_SKIP);
    servo1.setMaxPWM(DCMT_SERVO_MAX_PWM);
    servo2.setMaxPWM(DCMT_SERVO_MAX_PWM);
    servo1.setAccuracy(DCMT_SERVO_ACCURACY);
    servo2.setAccuracy(DCMT_SERVO_ACCURACY);
    // Stall faults (#64): the library latches a stall in run(), which only
    // closed loop calls; checkMotorFaults() turns it into DCMT_FAULT_*.
    servo1.enableStallDetection(DCMT_STALL_TIMEOUT_MS, DCMT_STALL_MIN_COUNTS);
    servo2.enableStallDetection(DCMT_STALL_TIMEOUT_MS, DCMT_STALL_MIN_COUNTS);

#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
    servo1.setCurrentPosition(motor1Encoder.read());
#endif
#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
    servo2.setCurrentPosition(motor2Encoder.read());
#endif

#if DCMT_ENABLE_SPEED_LOOP
    apply_speed_pid_if_needed(slice);
    apply_speed_ff_if_needed(slice);
    tacho1.setSpeedRPM(0);
    tacho2.setSpeedRPM(0);
#endif

    slice.motor1Position = static_cast<int32_t>(servo1.getActualPosition());
    slice.motor2Position = static_cast<int32_t>(servo2.getActualPosition());

#if DCMT_HAS_ANALOG_INPUTS
    analogInputsBegin();
#endif

    timing.lastSerialPrint = millis();
    appliedMode1 = slice.mode1;
    appliedMode2 = slice.mode2;
}

// Red while the e-stop is held, amber while a command-watchdog trip or a
// latched motor fault holds the motors (the hold motorControlLogic() applies),
// green otherwise; red wins over amber. StatusLed writes only on a change.
// Called from loop() only. The boot wait in setup() polls the e-stop too, and
// when that wrote the LED, its first pass replaced the boot blue within
// microseconds.
void updateStatusLed()
{
#if DCMT_HAS_STATUS_LED
    statusLed.set(bsc::StatusLed::stateFor(estopInput.asserted(), commandWatchdog.tripped() || motorFaults != 0));
#endif
}

// The line is sampled every pass by estopInput.poll(), not edge-triggered.
// The first LOW sample asserts the e-stop, so bounce or an edge train cannot
// postpone a stop (#39); release needs the line HIGH for 25 ms without a
// single LOW sample. By the time Pressed arrives here, estopInput has set
// asserted() and counted the press with interrupts off, so the I2C handlers
// already refuse actuating commands.
void processEStop(bsc::EStop::Event e)
{
    if (e == bsc::EStop::Pressed)
    {
        stop_control_loops();
        motor1_brake();
        motor2_brake();

        // The press holds like a watchdog trip (DCMT_CAP_ESTOP_HOLD): both
        // brake flags set and the position setpoints at the encoders, so the
        // release moves nothing and a later brake release holds position.
        // Read the encoders outside the masked window (Encoder::read()
        // re-enables interrupts).
        const int32_t pos1 = static_cast<int32_t>(servo1.getActualPosition());
        const int32_t pos2 = static_cast<int32_t>(servo2.getActualPosition());

        // The handlers have refused actuating commands since the press was
        // asserted, so none can be stored after these fields are reset.
        noInterrupts();
        slice.motor1PWM = 0;
        slice.motor2PWM = 0;
        slice.motor1Speed = 0;
        slice.motor2Speed = 0;
        slice.motor1SpeedSetpoint = 0;
        slice.motor2SpeedSetpoint = 0;
        slice.motor1Brake = true;
        slice.motor2Brake = true;
        slice.motor1PositionSetpoint = pos1;
        slice.motor2PositionSetpoint = pos2;
        slice.motor1Position = pos1;
        slice.motor2Position = pos2;
        holdResyncMask = HOLD_RESYNC_M1 | HOLD_RESYNC_M2;
        interrupts();
        SLICE_DEBUG_PRINTLN(F("ESTOP PRESSED!"));
    }
    else if (e == bsc::EStop::Released)
    {
        // Nothing resumes: the controller re-commands after a release.
        SLICE_DEBUG_PRINTLN(F("ESTOP RELEASED!"));
    }
}

void watchdogLogic()
{
    // Acts only on the pass that trips: motorControlLogic(), which loop()
    // runs next, holds the brakes on every pass while the trip is set, armed
    // or not (#38).
    //
    // True once, on the pass that trips, and never while disarmed or already
    // tripped. commandWatchdog has latched the trip with interrupts off
    // before it returns, so the I2C handlers already refuse actuating
    // commands.
    if (!commandWatchdog.check(millis()))
        return;

    stop_control_loops();
    motor1_brake();
    motor2_brake();

    // Clearing a trip resumes nothing: the operator re-commands afterwards.
    // So the trip leaves no motion pending: PWM and speed setpoints zeroed,
    // both brake flags set, and the position setpoints moved to where the
    // shafts are now, so a later brake release holds position instead of
    // finishing an interrupted move (motorControlLogic() keeps them synced
    // while the shafts coast during the hold). Read the encoders here,
    // outside the masked window (Encoder::read() re-enables interrupts), not
    // from slice.motorNPosition, which is one loop stale.
    const int32_t pos1 = static_cast<int32_t>(servo1.getActualPosition());
    const int32_t pos2 = static_cast<int32_t>(servo2.getActualPosition());

    // The handlers have refused actuating commands since the trip latched,
    // so none can be stored after these fields are reset.
    noInterrupts();
    slice.motor1PWM = 0;
    slice.motor2PWM = 0;
    slice.motor1Speed = 0;
    slice.motor2Speed = 0;
    slice.motor1SpeedSetpoint = 0;
    slice.motor2SpeedSetpoint = 0;
    slice.motor1Brake = true;
    slice.motor2Brake = true;
    slice.motor1PositionSetpoint = pos1;
    slice.motor2PositionSetpoint = pos2;
    holdResyncMask = HOLD_RESYNC_M1 | HOLD_RESYNC_M2;
    interrupts();
    SLICE_DEBUG_PRINTLN(F("WATCHDOG TRIPPED: bus silent, motors braked"));
}

// Call inside the commit window with this pass's positions. After a hold
// ends, a motor whose hold-engaged brake is still on keeps its position
// setpoint on its encoder, so SET_BRAKE(0,0) holds where the shaft crept
// to rather than driving it back (DCMT_CAP_ESTOP_HOLD). Releasing that
// brake, or a new setpoint for that motor, clears its holdResyncMask bit,
// so a setpoint the controller sends is never overwritten. The speed
// setpoints need no follow: the hold zeroed them, and only a speed-loop
// SET_SETPOINT or serial M1SPEED=/M2SPEED= sets them again.
static void follow_held_setpoints(int32_t pos1, int32_t pos2)
{
    if (slice.motor1Brake && (holdResyncMask & HOLD_RESYNC_M1))
        slice.motor1PositionSetpoint = pos1;
    if (slice.motor2Brake && (holdResyncMask & HOLD_RESYNC_M2))
        slice.motor2PositionSetpoint = pos2;
}

void motorControlLogic()
{
    // Snapshot only the scalar control inputs in a short masked window.
    // Copying the whole ~72-byte DCMT_SLICE here (~20-36 us with interrupts
    // off, every iteration) held off TWI ISR entry at the SLA+R boundary; the
    // resulting clock stretch is mishandled by Linux SBC I2C controllers and
    // corrupted ~30% of CRUMBS state queries (#3). Keep every cli window in
    // this loop under ~10 us. PID tunings are fetched in a separate short
    // window only when a closed-loop mode needs them; a torn view across the
    // two windows self-corrects next iteration.
    DCMT_SLICE local;
    // A latched motor fault (#64) holds as a watchdog trip does.
    const bool held = estopInput.asserted() || commandWatchdog.tripped() || motorFaults != 0;
    noInterrupts();
    local.mode1 = slice.mode1;
    local.mode2 = slice.mode2;
    local.motor1Brake = slice.motor1Brake;
    local.motor2Brake = slice.motor2Brake;
    local.motor1PWM = slice.motor1PWM;
    local.motor2PWM = slice.motor2PWM;
    local.motor1PositionSetpoint = slice.motor1PositionSetpoint;
    local.motor2PositionSetpoint = slice.motor2PositionSetpoint;
    local.motor1SpeedSetpoint = slice.motor1SpeedSetpoint;
    local.motor2SpeedSetpoint = slice.motor2SpeedSetpoint;
    interrupts();

    // A tripped command watchdog holds the same safe state as a signal-wired
    // e-stop until an explicit clear releases the trip — mirrors RLHT's
    // relayControlLogic, which guards the e-stop and the trip together. Without the
    // trip half, the OPEN_LOOP write(0) / CLOSED_LOOP servo.run() below
    // release the brake that watchdogLogic() engaged, so brake+PWM toggle every
    // loop: an audible driver whine and a soft oscillating brake instead of a
    // clean hard-brake on a driven motor (feastorg/Slice_DCMT#11).
    if (held)
    {
        // brake() only, with no write(0) first: write() releases the brake
        // pin, so alternating them on every pass toggles the driver at loop
        // frequency, an audible squeal (found live at the first watchdog
        // trip). This branch runs on every pass while an e-stop or a watchdog
        // trip is held, or a fault is latched.
        stop_control_loops();
        motor1_brake();
        motor2_brake();

        // The LMD18200 brake is dynamic, so a shaft keeps coasting after the
        // trip or press synced the setpoints. Re-sync them to the encoders
        // every loop of the hold, so a brake release after the clear or
        // release holds where the shaft stopped instead of driving it back
        // by the coast distance, and publish the positions, which the mode
        // branches below would otherwise leave frozen for GET_STATE. This
        // runs here, not in watchdogLogic(), which acts only on the pass
        // that trips.
        // Read before the masked window: Encoder::read() re-enables
        // interrupts.
        //
        // The release then starts the PID cleanly only because
        // stop_control_loops() -> DCMotorServo::stop()/haltMotor() zeroes
        // _PID_output (DCMotorServo 1.0.1 to 1.2.0). Without that, the
        // first run() after a release lunges on the stale output. Check it
        // again on a DCMotorServo bump.
        const int32_t h1 = static_cast<int32_t>(servo1.getActualPosition());
        const int32_t h2 = static_cast<int32_t>(servo2.getActualPosition());
        noInterrupts();
        if (commandWatchdog.tripped() || estopInput.asserted() || motorFaults != 0)
        {
            slice.motor1PositionSetpoint = h1;
            slice.motor2PositionSetpoint = h2;
        }
        slice.motor1Position = h1;
        slice.motor2Position = h2;
        interrupts();
        return;
    }

    // A mode a motor can't run (no encoder, a loop this build leaves out, an
    // undefined value) gets past the refusals only by a direct write; fail
    // safe to open loop with both motors braked.
    if (dcmt_mode_refuse_reason(local.mode1, 1) != 0 || dcmt_mode_refuse_reason(local.mode2, 2) != 0)
    {
        noInterrupts();
        slice.mode1 = OPEN_LOOP;
        slice.mode2 = OPEN_LOOP;
        slice.motor1Brake = true;
        slice.motor2Brake = true;
        interrupts();
        SLICE_DEBUG_PRINTLN(F("ERROR: Unknown mode, forcing OPEN_LOOP with brakes."));
        return;
    }

    apply_mode_transition(local);

#if DCMT_HAS_POSITION_LOOP
    // Each motor runs its own mode (bread-crumbs-contracts#88). The tunings are fetched only
    // when a motor runs a loop that uses them.
    if (local.mode1 != OPEN_LOOP || local.mode2 != OPEN_LOOP)
        refresh_tunings_cache();
    if (local.mode1 == CLOSED_LOOP_POSITION || local.mode2 == CLOSED_LOOP_POSITION)
    {
        local.posPid1 = cachedPosPid1;
        local.posPid2 = cachedPosPid2;
        apply_position_pid_if_needed(local);
    }
#endif
#if DCMT_ENABLE_SPEED_LOOP
    if (local.mode1 == CLOSED_LOOP_SPEED || local.mode2 == CLOSED_LOOP_SPEED)
    {
        local.speedPid1 = cachedSpeedPid1;
        local.speedPid2 = cachedSpeedPid2;
        local.speedFf1 = cachedSpeedFf1;
        local.speedFf2 = cachedSpeedFf2;
        apply_speed_pid_if_needed(local);
        apply_speed_ff_if_needed(local);
    }
    local.motor1Speed = run_motor(local.mode1, local.motor1Brake, local.motor1PWM, local.motor1PositionSetpoint,
                                  local.motor1SpeedSetpoint, servo1, tacho1, motor1_write, motor1_brake);
    local.motor2Speed = run_motor(local.mode2, local.motor2Brake, local.motor2PWM, local.motor2PositionSetpoint,
                                  local.motor2SpeedSetpoint, servo2, tacho2, motor2_write, motor2_brake);
#else
    local.motor1Speed = run_motor(local.mode1, local.motor1Brake, local.motor1PWM, local.motor1PositionSetpoint,
                                  servo1, motor1_write, motor1_brake);
    local.motor2Speed = run_motor(local.mode2, local.motor2Brake, local.motor2PWM, local.motor2PositionSetpoint,
                                  servo2, motor2_write, motor2_brake);
#endif

    local.motor1Position = static_cast<int32_t>(servo1.getActualPosition());
    local.motor2Position = static_cast<int32_t>(servo2.getActualPosition());

    // Commit outputs atomically (reply_get_state reads from slice in ISR).
    // motor1PWM/motor2PWM are handler-owned inputs — only zero them when braking.
    noInterrupts();
    if (local.motor1Brake) slice.motor1PWM = 0;
    if (local.motor2Brake) slice.motor2PWM = 0;
    follow_held_setpoints(local.motor1Position, local.motor2Position);
    slice.motor1Position = local.motor1Position;
    slice.motor2Position = local.motor2Position;
    slice.motor1Speed = local.motor1Speed;
    slice.motor2Speed = local.motor2Speed;
    interrupts();
}

// Latch fault bits and hold the safe state a watchdog trip holds (#64,
// DCMT_CAP_FAULTS): both motors braked, PWM commands and speed setpoints 0,
// both brake flags set, and the position setpoints on the encoders, which
// motorControlLogic()'s held branch keeps following. The bits are set
// first, with interrupts off, so the I2C handlers refuse actuating commands
// before the fields below are reset. Clearing resumes nothing.
static void latchFaults(uint8_t bits)
{
    noInterrupts();
    motorFaults |= bits;
    interrupts();

    stop_control_loops();
    motor1_brake();
    motor2_brake();

    // Read the encoders outside the masked window (Encoder::read()
    // re-enables interrupts).
    const int32_t pos1 = static_cast<int32_t>(servo1.getActualPosition());
    const int32_t pos2 = static_cast<int32_t>(servo2.getActualPosition());

    noInterrupts();
    slice.motor1PWM = 0;
    slice.motor2PWM = 0;
    slice.motor1Speed = 0;
    slice.motor2Speed = 0;
    slice.motor1SpeedSetpoint = 0;
    slice.motor2SpeedSetpoint = 0;
    slice.motor1Brake = true;
    slice.motor2Brake = true;
    slice.motor1PositionSetpoint = pos1;
    slice.motor2PositionSetpoint = pos2;
    holdResyncMask = HOLD_RESYNC_M1 | HOLD_RESYNC_M2;
    interrupts();
    SLICE_DEBUG_PRINTLN(F("MOTOR STALL: motors braked until FAULTCLEAR"));
}

// Runs after motorControlLogic() on every pass. DCMotorServo latches a stall
// in run() when a motor is driven for DCMT_STALL_TIMEOUT_MS without moving
// DCMT_STALL_MIN_COUNTS, and has braked that motor itself. motorFaults is
// the latch from then on, so the library's is cleared here: CLEAR_FAULTS
// runs in the I2C interrupt, where clearStall() can't be called (it reads
// the encoder, and Encoder::read() re-enables interrupts). While motorFaults
// is set the held branch stops both loops on every pass, so run() is not
// called and nothing is detected until the clear.
void checkMotorFaults()
{
    uint8_t bits = 0;
    if (servo1.isStalled())
    {
        bits |= DCMT_FAULT_M1_STALL;
        servo1.clearStall();
    }
    if (servo2.isStalled())
    {
        bits |= DCMT_FAULT_M2_STALL;
        servo2.clearStall();
    }
    if (bits != 0)
        latchFaults(bits);
}
