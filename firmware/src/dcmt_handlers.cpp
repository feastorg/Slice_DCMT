#include <Arduino.h>
#include <crumbs.h>
#include <crumbs_message_helpers.h>

#include <bread/dcmt_ops.h>

#include "globals.h"
#if DCMT_HAS_ANALOG_INPUTS
#include "analog_inputs.h"
#endif

// While a watchdog trip or a hardware e-stop is held, or a motor fault is
// latched, SET_OPEN_LOOP, SET_SETPOINT, SET_MODE and a brake release are
// refused rather than stored: clearing the trip or the fault, or releasing
// the e-stop, resumes nothing, and the operator re-commands afterwards
// (DCMT_CAP_ESTOP_HOLD, DCMT_CAP_FAULTS). bread-slice-core latches the trip
// and asserts the e-stop, and latchFaults() sets the fault bits, with
// interrupts off before the outputs are zeroed, so these ISR-side checks
// cannot let a command in after the reset.
//
// Every SET this firmware does not act on in full is refused with a
// BREAD_REFUSE_* reason (bread_refuse.h), so GET_ACK reports it refused
// rather than applied; GET_CAPS advertises DCMT_CAP_REFUSES. A frame acted on
// in part applies what it can before refusing.

// 0 if motor (1 or 2) can run mode in this build, else the reason to refuse
// it with. A closed mode needs the loop built and an encoder on that motor's
// port (module major 5, bread-crumbs-contracts#88).
uint8_t dcmt_mode_refuse_reason(uint8_t mode, uint8_t motor)
{
    if (mode == OPEN_LOOP)
        return 0;
    if (mode != CLOSED_LOOP_POSITION && mode != CLOSED_LOOP_SPEED)
        return BREAD_REFUSE_UNDEFINED_VALUE;
    const bool encoder = (motor == 1) ? DCMT_M1_HAS_ENCODER : DCMT_M2_HAS_ENCODER;
    if (!encoder)
        return BREAD_REFUSE_NOT_BUILT;
#if DCMT_ENABLE_SPEED_LOOP
    return 0;
#else
    return (mode == CLOSED_LOOP_SPEED) ? BREAD_REFUSE_NOT_BUILT : 0;
#endif
}

// 0 if no hold is in force, else the reason to refuse an actuating command
// with. An e-stop wins over a watchdog trip, and both over a latched fault:
// clearing one does not lift the others.
static uint8_t hold_refuse_reason()
{
    if (estopInput.asserted())
        return BREAD_REFUSE_ESTOP;
    if (commandWatchdog.tripped())
        return BREAD_REFUSE_WATCHDOG_TRIP;
    if (motorFaults != 0)
        return BREAD_REFUSE_FAULT;
    return 0;
}

void handler_set_open_loop(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_open_loop_t v;
    (void)opcode;
    (void)user_data;

    if (dcmt_set_open_loop_unpack(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }
    const uint8_t hold = hold_refuse_reason();
    if (hold != 0)
    {
        (void)crumbs_refuse(ctx, hold);
        return;
    }

    // Each motor takes its PWM only in open loop. A motor in a closed mode
    // must be sent 0: anything else refuses the frame and applies neither
    // (module major 5, bread-crumbs-contracts#88).
    if ((slice.mode1 != OPEN_LOOP && v.m1_pwm != 0) || (slice.mode2 != OPEN_LOOP && v.m2_pwm != 0))
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_WRONG_MODE);
        return;
    }

    // A PWM outside -DCMT_PWM_MAX..DCMT_PWM_MAX is not one the contract
    // defines: that motor keeps its PWM, the other still takes its own, and
    // the frame is refused.
    const bool m1_ok = (v.m1_pwm >= -DCMT_PWM_MAX && v.m1_pwm <= DCMT_PWM_MAX);
    const bool m2_ok = (v.m2_pwm >= -DCMT_PWM_MAX && v.m2_pwm <= DCMT_PWM_MAX);
    if (m1_ok && slice.mode1 == OPEN_LOOP)
        slice.motor1PWM = v.m1_pwm;
    if (m2_ok && slice.mode2 == OPEN_LOOP)
        slice.motor2PWM = v.m2_pwm;
    if (!m1_ok || !m2_ok)
        (void)crumbs_refuse(ctx, BREAD_REFUSE_UNDEFINED_VALUE);
}

void handler_set_brake(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_brake_t v;
    (void)opcode;
    (void)user_data;

    if (dcmt_set_brake_unpack(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }

    // Engaging a brake is always allowed; releasing one is not while a
    // watchdog trip or an e-stop is held. A frame that asks for a release
    // then still engages any brake it names, and is refused for the ignored
    // release. A release that is applied ends that motor's hold re-sync.
    const uint8_t hold = hold_refuse_reason();
    if (v.m1_brake != 0)
    {
        slice.motor1Brake = true;
    }
    else if (hold == 0)
    {
        slice.motor1Brake = false;
        holdResyncMask &= (uint8_t)~HOLD_RESYNC_M1;
    }
    if (v.m2_brake != 0)
    {
        slice.motor2Brake = true;
    }
    else if (hold == 0)
    {
        slice.motor2Brake = false;
        holdResyncMask &= (uint8_t)~HOLD_RESYNC_M2;
    }

    if (hold != 0 && (v.m1_brake == 0 || v.m2_brake == 0))
        (void)crumbs_refuse(ctx, hold);
}

void handler_set_mode(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_mode_t v;
    (void)opcode;
    (void)user_data;

    if (dcmt_parse_set_mode_payload(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }
    const uint8_t hold = hold_refuse_reason();
    if (hold != 0)
    {
        (void)crumbs_refuse(ctx, hold);
        return;
    }

    // Both motors or neither: a motor that can't run its mode refuses the
    // frame, motor 1's reason first.
    uint8_t reason = dcmt_mode_refuse_reason(v.mode1, 1);
    if (reason == 0)
        reason = dcmt_mode_refuse_reason(v.mode2, 2);
    if (reason != 0)
    {
        (void)crumbs_refuse(ctx, reason);
        return;
    }
    // Leaving open loop clears that motor's open-loop PWM, so a later return
    // to open loop starts from 0.
    slice.mode1 = static_cast<ControlModes>(v.mode1);
    slice.mode2 = static_cast<ControlModes>(v.mode2);
    if (slice.mode1 != OPEN_LOOP)
        slice.motor1PWM = 0;
    if (slice.mode2 != OPEN_LOOP)
        slice.motor2PWM = 0;
}

#if DCMT_HAS_POSITION_LOOP
static bool target_in_range(int32_t t, int32_t max)
{
    return t >= -max && t <= max;
}
#endif

// SET_SETPOINT, module major 4 (bread-crumbs-contracts#73): one 9-byte form,
// [loop:u8][target1:i32][target2:i32], writing the setpoints of the loop
// named by loop (DCMT_PID_LOOP_*). Setpoints persist across modes so a
// controller can load both before the mode. A target out of the loop's
// range refuses the whole frame: position targets stop at
// DCMT_POSITION_TARGET_MAX, where DCMotorServo's float error is exact, and
// speed targets at DCMT_SPEED_TARGET_MAX, the i16 speed setpoints.
void handler_set_setpoint(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_setpoint_t v;
    (void)opcode;
    (void)user_data;

    if (dcmt_parse_set_setpoint_payload(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }

    const uint8_t hold = hold_refuse_reason();
    if (hold != 0)
    {
        (void)crumbs_refuse(ctx, hold);
        return;
    }

#if DCMT_HAS_POSITION_LOOP
    if (v.loop == DCMT_PID_LOOP_POSITION)
    {
        if (!target_in_range(v.target1, DCMT_POSITION_TARGET_MAX) ||
            !target_in_range(v.target2, DCMT_POSITION_TARGET_MAX))
        {
            (void)crumbs_refuse(ctx, BREAD_REFUSE_UNDEFINED_VALUE);
            return;
        }
        // A new position setpoint ends the post-hold follow for both motors,
        // so the controller's target stands as sent.
        slice.motor1PositionSetpoint = v.target1;
        slice.motor2PositionSetpoint = v.target2;
        holdResyncMask = 0;
    }
#if DCMT_ENABLE_SPEED_LOOP
    else if (v.loop == DCMT_PID_LOOP_SPEED)
    {
        if (!target_in_range(v.target1, DCMT_SPEED_TARGET_MAX) ||
            !target_in_range(v.target2, DCMT_SPEED_TARGET_MAX))
        {
            (void)crumbs_refuse(ctx, BREAD_REFUSE_UNDEFINED_VALUE);
            return;
        }
        // The follow keeps the position setpoints on the encoder; a speed
        // target leaves it running.
        slice.motor1SpeedSetpoint = (int16_t)v.target1;
        slice.motor2SpeedSetpoint = (int16_t)v.target2;
    }
#endif
    else
    {
        (void)crumbs_refuse(ctx, v.loop == DCMT_PID_LOOP_SPEED ? BREAD_REFUSE_NOT_BUILT : BREAD_REFUSE_UNDEFINED_VALUE);
        return;
    }
#else
    // Open loop only (DCMT_PORTn_INPUT): no loop here takes a setpoint.
    (void)crumbs_refuse(ctx, (v.loop == DCMT_PID_LOOP_POSITION || v.loop == DCMT_PID_LOOP_SPEED)
                                 ? BREAD_REFUSE_NOT_BUILT
                                 : BREAD_REFUSE_UNDEFINED_VALUE);
#endif
}

void handler_set_pid(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_pid_t v;
    (void)opcode;
    (void)user_data;

    // Exactly DCMT_SET_PID_PAYLOAD_LEN bytes (dcmt_set_pid_unpack alone accepts
    // trailing bytes), or refuse and apply nothing.
    if (dcmt_parse_set_pid_payload(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }

    const float kp1 = static_cast<float>(v.kp1_x1000) / 1000.0f;
    const float ki1 = static_cast<float>(v.ki1_x1000) / 1000.0f;
    const float kd1 = static_cast<float>(v.kd1_x1000) / 1000.0f;
    const float kp2 = static_cast<float>(v.kp2_x1000) / 1000.0f;
    const float ki2 = static_cast<float>(v.ki2_x1000) / 1000.0f;
    const float kd2 = static_cast<float>(v.kd2_x1000) / 1000.0f;

    // Contracts 0.7.0: the gains tune the loop named by v.loop on both motors;
    // the other loop keeps its gains. DCMT_PID_LOOP_SPEED when the speed loop
    // is not built, and a loop the contract does not define, are refused and
    // nothing is applied. Tunings persist across modes so a controller can
    // preload them.
#if DCMT_HAS_POSITION_LOOP
    if (v.loop == DCMT_PID_LOOP_POSITION)
    {
        slice.posPid1 = {kp1, ki1, kd1};
        slice.posPid2 = {kp2, ki2, kd2};
        tuningsGen++;
    }
#if DCMT_ENABLE_SPEED_LOOP
    else if (v.loop == DCMT_PID_LOOP_SPEED)
    {
        // Module major 3: kp PWM per RPM, ki PWM per RPM-second. kd is
        // stored but the speed loop (a PI) doesn't use it.
        slice.speedPid1 = {kp1, ki1, kd1};
        slice.speedPid2 = {kp2, ki2, kd2};
        tuningsGen++;
    }
#endif
    else
    {
        (void)crumbs_refuse(ctx, v.loop == DCMT_PID_LOOP_SPEED ? BREAD_REFUSE_NOT_BUILT : BREAD_REFUSE_UNDEFINED_VALUE);
        return;
    }
#else
    // Open loop only (DCMT_PORTn_INPUT): no loop here takes gains.
    (void)kp1;
    (void)ki1;
    (void)kd1;
    (void)kp2;
    (void)ki2;
    (void)kd2;
    (void)crumbs_refuse(ctx, (v.loop == DCMT_PID_LOOP_POSITION || v.loop == DCMT_PID_LOOP_SPEED)
                                 ? BREAD_REFUSE_NOT_BUILT
                                 : BREAD_REFUSE_UNDEFINED_VALUE);
#endif
}

// SET_SPEED_FF (DCMT_CAP_SPEED_FEEDFORWARD): the speed loop's per-motor
// feedforward and trim bound, as SET_PID is its gains. Like SET_PID it is a
// configuration write, taken during a hold: a malformed payload is refused
// MALFORMED, a build without the speed loop refuses it NOT_BUILT, and
// either stores nothing. Every value a field can hold is defined, so there
// is no UNDEFINED_VALUE. The loop applies it on the next speed-mode pass.
void handler_set_speed_ff(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    dcmt_set_speed_ff_t v;
    (void)opcode;
    (void)user_data;

    if (dcmt_parse_set_speed_ff_payload(data, data_len, &v) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }
#if DCMT_ENABLE_SPEED_LOOP
    slice.speedFf1.pwmStatic = v.static1;
    slice.speedFf1.rpmPerPwmX1000 = v.rpm_per_pwm1_x1000;
    slice.speedFf1.trim = v.trim1;
    slice.speedFf2.pwmStatic = v.static2;
    slice.speedFf2.rpmPerPwmX1000 = v.rpm_per_pwm2_x1000;
    slice.speedFf2.trim = v.trim2;
    tuningsGen++;
#else
    (void)crumbs_refuse(ctx, BREAD_REFUSE_NOT_BUILT);
#endif
}

void handler_set_watchdog(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    uint16_t timeout_ms = 0;
    uint8_t flags = 0;
    (void)opcode;
    (void)user_data;

    if (crumbs_msg_read_u16(data, data_len, 0, &timeout_ms) != 0)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }
    // The lease form (DCMT_CAP_WATCHDOG_LEASE): a third byte of flags. A flag
    // this firmware does not define is refused and nothing is armed, so a
    // controller never believes a lease it did not get.
    if (data_len >= BREAD_WATCHDOG_SET_LEASE_PAYLOAD_LEN)
    {
        (void)crumbs_msg_read_u8(data, data_len, 2, &flags);
        if ((flags & ~BREAD_WATCHDOG_FLAG_COMMANDS_ONLY) != 0)
        {
            (void)crumbs_refuse(ctx, BREAD_REFUSE_UNDEFINED_VALUE);
            return;
        }
    }
    watchdogCommandsOnly = (flags & BREAD_WATCHDOG_FLAG_COMMANDS_ONLY) != 0;

    // Arms, re-arms or disarms (0) and stamps liveness. It does not clear a
    // latched trip: re-arming is safe to send while tripped, and releasing
    // the hold is a separate, explicit act (handler_clear_watchdog_trip).
    commandWatchdog.arm(timeout_ms, millis());
}

void handler_clear_watchdog_trip(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    (void)opcode;
    (void)data;
    (void)user_data;

    // BREAD_OP_CLEAR_WATCHDOG_TRIP: an operator's acknowledgement that
    // releasing the hold is safe. Clears the trip and nothing else: the
    // timeout, armed state and trip count are left as they are (liveness is
    // stamped by on_crumbs_message, as for any valid frame).
    //
    // The payload is empty by contract. A non-empty one is refused and the
    // trip stays set, so a future payload form is never taken for a clear.
    if (data_len != BREAD_WATCHDOG_CLEAR_TRIP_PAYLOAD_LEN)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }
    commandWatchdog.clear();
}

void handler_clear_faults(crumbs_context_t *ctx, uint8_t opcode, const uint8_t *data, uint8_t data_len, void *user_data)
{
    (void)opcode;
    (void)data;
    (void)user_data;

    // Empty, like CLEAR_WATCHDOG_TRIP: a frame with a payload is refused
    // and the faults stay latched.
    if (data_len != BREAD_FAULTS_CLEAR_PAYLOAD_LEN)
    {
        (void)crumbs_refuse(ctx, BREAD_REFUSE_MALFORMED);
        return;
    }

    // BREAD_OP_CLEAR_FAULTS: an operator's acknowledgement that the cause is
    // dealt with. Clears every fault and resumes nothing: the brakes the
    // latch engaged stay engaged and the speed setpoints and PWM commands it
    // zeroed are still 0. DCMotorServo's own stall latch was cleared when
    // this one was set (checkMotorFaults()), so a shaft that is still
    // stalled latches again only once it is driven for the timeout.
    motorFaults = 0;
}

void reply_version(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    (void)ctx;
    (void)user_data;
    // Every reply build proves a live master (SET_REPLY staging frames are
    // not dispatched to on_message, so this is where poll traffic stamps).
    livenessStamp();
    crumbs_build_version_reply(reply, DCMT_TYPE_ID, DCMT_MODULE_VER_MAJOR, DCMT_MODULE_VER_MINOR, DCMT_MODULE_VER_PATCH);
}

void reply_get_state(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    uint8_t flags = 0;
    (void)ctx;
    (void)user_data;

    // The controller's periodic state poll is the primary liveness signal.
    livenessStamp();

    if (estopInput.asserted())
        flags |= DCMT_FLAG_ESTOP;
    if (slice.motor1Brake)
        flags |= DCMT_FLAG_BRAKE1;
    if (slice.motor2Brake)
        flags |= DCMT_FLAG_BRAKE2;
    if (motorFaults != 0)
        flags |= DCMT_FLAG_FAULT;

    // spd1/spd2: tachometer only runs in CLOSED_LOOP_SPEED — BREAD_INVALID_I16 otherwise.
#if DCMT_ENABLE_SPEED_LOOP
    int16_t spd1 = (slice.mode1 == CLOSED_LOOP_SPEED) ? slice.motor1Speed : BREAD_INVALID_I16;
    int16_t spd2 = (slice.mode2 == CLOSED_LOOP_SPEED) ? slice.motor2Speed : BREAD_INVALID_I16;
#else
    int16_t spd1 = BREAD_INVALID_I16;
    int16_t spd2 = BREAD_INVALID_I16;
#endif

    // Fixed payload layout across all modes, declared once in dcmt_ops.h
    // (dcmt_state): [mode1][mode2][flags][m1_pwm][m2_pwm][pos1][pos2][spd1][spd2]
    // [estop_count]. The positions are the full encoder counts (bread-crumbs-contracts#73).
    dcmt_state_t st;
    st.mode1 = static_cast<uint8_t>(slice.mode1);
    st.mode2 = static_cast<uint8_t>(slice.mode2);
    st.flags = flags;
    st.m1_pwm = motor1AppliedPWM;
    st.m2_pwm = motor2AppliedPWM;
    st.pos1 = slice.motor1Position;
    st.pos2 = slice.motor2Position;
    st.spd1 = spd1;
    st.spd2 = spd2;
    st.estop_count = estopInput.count();

    crumbs_msg_init(reply, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    (void)dcmt_state_pack(reply, &st);
}

// GET_SETPOINTS (bread-crumbs-contracts#73): both loops' stored setpoints, whatever the mode,
// including those the firmware moved itself in a hold. Runs in the I2C
// interrupt, and every main-loop write to them is in a masked window, so
// the 32-bit values cannot tear.
void reply_get_setpoints(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    (void)ctx;
    (void)user_data;

    livenessStamp();

    dcmt_setpoints_t sp;
    sp.pos_sp1 = slice.motor1PositionSetpoint;
    sp.pos_sp2 = slice.motor2PositionSetpoint;
    sp.spd_sp1 = slice.motor1SpeedSetpoint;
    sp.spd_sp2 = slice.motor2SpeedSetpoint;

    crumbs_msg_init(reply, DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS);
    (void)dcmt_setpoints_pack(reply, &sp);
}

void reply_get_caps(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
#if DCMT_HAS_POSITION_LOOP
    uint8_t level = DCMT_CAP_LEVEL_2;
    uint32_t flags = DCMT_CAP_BASELINE_FLAGS | DCMT_CAP_CLOSED_LOOP_POSITION | DCMT_CAP_PID_TUNING |
                     DCMT_CAP_CMD_WATCHDOG | DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_ESTOP_HOLD |
                     DCMT_CAP_REFUSES | DCMT_CAP_WATCHDOG_LEASE | DCMT_CAP_FAULTS;
#else
    // Open loop only (DCMT_PORTn_INPUT): none of the closed-loop flags, and
    // not DCMT_CAP_FAULTS, whose only fault is a stall, which needs closed
    // loop. GET_FAULTS (always 0) and CLEAR_FAULTS are still answered.
    uint8_t level = DCMT_CAP_LEVEL_1;
    uint32_t flags = DCMT_CAP_BASELINE_FLAGS | DCMT_CAP_CMD_WATCHDOG | DCMT_CAP_CLEAR_WATCHDOG_TRIP |
                     DCMT_CAP_ESTOP_HOLD | DCMT_CAP_REFUSES | DCMT_CAP_WATCHDOG_LEASE;
#endif
    (void)ctx;
    (void)user_data;

    livenessStamp();

#if DCMT_ENABLE_SPEED_LOOP
    level = DCMT_CAP_LEVEL_3;
    flags |= DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_SPEED_FEEDFORWARD;
#endif
#if DCMT_HAS_ANALOG_INPUTS
    flags |= DCMT_CAP_INPUTS;
#endif
    // Each motor whose header is built as an encoder (contracts#87), closed
    // loop or not: a NONE or ANALOG port's position reads 0.
#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
    flags |= DCMT_CAP_ENCODER_M1;
#endif
#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
    flags |= DCMT_CAP_ENCODER_M2;
#endif

    (void)bread_caps_build_reply(reply, DCMT_TYPE_ID, level, flags);
}

#if DCMT_HAS_ANALOG_INPUTS
// GET_INPUTS (DCMT_CAP_INPUTS): the averaged counts of the analog pins. Runs
// in the I2C interrupt, so the published values cannot change under it.
void reply_get_inputs(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    (void)ctx;
    (void)user_data;
    // A reply build proves a live master too.
    livenessStamp();

    dcmt_inputs_t v;
    analogInputsRead(&v);
    crumbs_msg_init(reply, DCMT_TYPE_ID, DCMT_OP_GET_INPUTS);
    (void)dcmt_inputs_pack(reply, &v);
}
#endif

void reply_get_watchdog(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    uint16_t timeout_ms = commandWatchdog.timeoutMs();
    (void)ctx;
    (void)user_data;

    (void)bread_watchdog_build_reply(reply, DCMT_TYPE_ID,
                                     timeout_ms != 0 ? 1 : 0, timeout_ms,
                                     commandWatchdog.tripped() ? 1 : 0, commandWatchdog.tripCount());
    // A reply build proves a live master too.
    livenessStamp();
}

void reply_get_faults(crumbs_context_t *ctx, crumbs_message_t *reply, void *user_data)
{
    (void)ctx;
    (void)user_data;
    (void)bread_faults_build_reply(reply, DCMT_TYPE_ID, motorFaults);
    // A reply build proves a live master too.
    livenessStamp();
}
