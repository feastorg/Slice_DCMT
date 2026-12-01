// Per-motor control modes (module major 5, bread-crumbs-contracts#88). SET_MODE is
// [mode1][mode2]; a motor runs a closed mode only when its port is an
// encoder and the loop is built, and a frame either motor can't run is
// refused with neither changed. A closed-mode motor must be sent 0 by
// SET_OPEN_LOOP. GET_STATE reports each motor's mode, and spdN only for a
// motor in closed-loop speed. Built for every env set, so each port
// combination checks its own refusals.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <LMD18200.h>
#include <bread/bread_caps.h>
#include <bread/dcmt_ops.h>

void setup();
void loop();
extern LMD18200 motor1Driver;
extern LMD18200 motor2Driver;

static void passes(int n)
{
    for (int i = 0; i < n; i++)
        loop();
}

static bool refused(uint8_t reason)
{
    const crumbs_ack_t a = host_read_ack();
    return a.status == CRUMBS_ACK_REFUSED && a.reason == reason;
}

static bool applied() { return host_read_ack().status == CRUMBS_ACK_APPLIED; }

static void open_loop(int16_t m1, int16_t m2)
{
    const uint8_t p[4] = {(uint8_t)(m1 & 0xFF), (uint8_t)((uint16_t)m1 >> 8), (uint8_t)(m2 & 0xFF),
                          (uint8_t)((uint16_t)m2 >> 8)};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, p, 4);
}

static bool get_state(dcmt_state_t *s)
{
    crumbs_message_t r;
    return host_query(DCMT_OP_GET_STATE, &r) && dcmt_parse_state_payload(r.data, r.data_len, s) == 0;
}

static bool modes_are(ControlModes m1, ControlModes m2) { return slice.mode1 == m1 && slice.mode2 == m2; }

// The reason SET_MODE gives for mode on a motor with or without an encoder.
static uint8_t expected(uint8_t mode, bool encoder)
{
    if (mode == DCMT_MODE_OPEN_LOOP)
        return 0;
    if (!encoder)
        return BREAD_REFUSE_NOT_BUILT;
    if (mode == DCMT_MODE_CLOSED_SPEED && !DCMT_ENABLE_SPEED_LOOP)
        return BREAD_REFUSE_NOT_BUILT;
    return 0;
}

int main()
{
    setup();
    passes(2);

    crumbs_message_t reply;
    bread_caps_result_t caps = {};
    host_check("GET_CAPS answers",
               host_query(BREAD_OP_GET_CAPS, &reply) && bread_caps_parse_payload(reply.data, reply.data_len, &caps) == 0);
    host_check("CLOSED_LOOP_POSITION is advertised exactly when a port is an encoder",
               ((caps.flags & DCMT_CAP_CLOSED_LOOP_POSITION) != 0) == (DCMT_M1_HAS_ENCODER || DCMT_M2_HAS_ENCODER));

    // Lengths: the major-4 1-byte form and 3 bytes are MALFORMED.
    const uint8_t one = DCMT_MODE_OPEN_LOOP;
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, &one, 1);
    host_check("the 1-byte SET_MODE is refused MALFORMED", refused(BREAD_REFUSE_MALFORMED));
    const uint8_t three[3] = {0, 0, 0};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, three, 3);
    host_check("a 3-byte SET_MODE is refused MALFORMED", refused(BREAD_REFUSE_MALFORMED));

    // Each closed mode on each motor, the other open: applied or refused as
    // that motor's port allows, and a refusal changes neither motor.
    const uint8_t closed[2] = {DCMT_MODE_CLOSED_POSITION, DCMT_MODE_CLOSED_SPEED};
    for (uint8_t c : closed)
    {
        host_set_modes(DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP);
        (void)host_read_ack();
        const uint8_t r1 = expected(c, DCMT_M1_HAS_ENCODER);
        host_set_modes(c, DCMT_MODE_OPEN_LOOP);
        host_check(c == DCMT_MODE_CLOSED_POSITION ? "motor 1 position: applied iff motor 1 can run it"
                                                  : "motor 1 speed: applied iff motor 1 can run it",
                   r1 == 0 ? (applied() && modes_are((ControlModes)c, OPEN_LOOP))
                           : (refused(r1) && modes_are(OPEN_LOOP, OPEN_LOOP)));

        host_set_modes(DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP);
        (void)host_read_ack();
        const uint8_t r2 = expected(c, DCMT_M2_HAS_ENCODER);
        host_set_modes(DCMT_MODE_OPEN_LOOP, c);
        host_check(c == DCMT_MODE_CLOSED_POSITION ? "motor 2 position: applied iff motor 2 can run it"
                                                  : "motor 2 speed: applied iff motor 2 can run it",
                   r2 == 0 ? (applied() && modes_are(OPEN_LOOP, (ControlModes)c))
                           : (refused(r2) && modes_are(OPEN_LOOP, OPEN_LOOP)));
    }

    // An undefined mode on either motor: UNDEFINED_VALUE, neither changes.
    host_set_modes(DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP);
    (void)host_read_ack();
    host_set_modes(DCMT_MODE_OPEN_LOOP, 0x07);
    host_check("an undefined mode for motor 2 is refused UNDEFINED_VALUE, neither changes",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) && modes_are(OPEN_LOOP, OPEN_LOOP));

    // Mixed modes, where a motor has an encoder: that motor closed, the other
    // open loop and driven by SET_OPEN_LOOP.
#if DCMT_HAS_POSITION_LOOP
    const uint8_t cm = DCMT_M1_HAS_ENCODER ? 1 : 2; // the closed motor
    const uint8_t mode = DCMT_ENABLE_SPEED_LOOP ? DCMT_MODE_CLOSED_SPEED : DCMT_MODE_CLOSED_POSITION;
    LMD18200 &openDriver = (cm == 1) ? motor2Driver : motor1Driver;
    host_servo_output[cm - 1] = 77; // what the closed motor's servo writes in position mode

    open_loop(cm == 1 ? 0 : 90, cm == 1 ? 90 : 0);
    host_check("open loop: the motor that stays open takes 90", applied());
    if (cm == 1)
        host_set_modes(mode, DCMT_MODE_OPEN_LOOP);
    else
        host_set_modes(DCMT_MODE_OPEN_LOOP, mode);
    host_check("mixed modes are applied", applied());
    passes(3);
    host_check("the open-loop motor keeps its PWM through the other's switch", openDriver.lastWrite == 90);

    dcmt_state_t s;
    host_check("GET_STATE reports each motor's mode",
               get_state(&s) && s.mode1 == (cm == 1 ? mode : DCMT_MODE_OPEN_LOOP) &&
                   s.mode2 == (cm == 1 ? DCMT_MODE_OPEN_LOOP : mode));
    const int16_t openSpd = (cm == 1) ? s.spd2 : s.spd1;
    const int16_t closedSpd = (cm == 1) ? s.spd1 : s.spd2;
    host_check("the open-loop motor's speed is the sentinel", openSpd == BREAD_INVALID_I16);
    host_check("the closed motor's speed is valid only in closed-loop speed",
               (mode == DCMT_MODE_CLOSED_SPEED) == (closedSpd != BREAD_INVALID_I16));

    // SET_OPEN_LOOP with nonzero for the closed motor: WRONG_MODE, and the
    // open motor's value is not applied either.
    open_loop(cm == 1 ? 50 : -120, cm == 1 ? -120 : 50);
    host_check("a nonzero PWM for the closed motor is refused WRONG_MODE", refused(BREAD_REFUSE_WRONG_MODE));
    passes(2);
    host_check("and the open motor keeps 90", openDriver.lastWrite == 90 &&
                                                  (cm == 1 ? slice.motor2PWM : slice.motor1PWM) == 90);

    // 0 for the closed motor, a new PWM for the open one: applied.
    open_loop(cm == 1 ? 0 : -120, cm == 1 ? -120 : 0);
    host_check("0 for the closed motor and -120 for the open one is applied", applied());
    passes(2);
    host_check("the open motor is driven at -120", openDriver.lastWrite == -120);
#if !DCMT_ENABLE_SPEED_LOOP
    LMD18200 &closedDriver = (cm == 1) ? motor1Driver : motor2Driver;
    host_check("the closed motor runs its servo, not the open-loop PWM", closedDriver.lastWrite == 77);
#endif

    // Back to open loop on both in one frame; leaving closed loop leaves the
    // closed motor's open-loop PWM at 0.
    host_set_modes(DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP);
    host_check("[open][open] is applied in one frame", applied() && modes_are(OPEN_LOOP, OPEN_LOOP));
    passes(2);
    host_check("the formerly closed motor's open-loop PWM is 0", (cm == 1 ? slice.motor1PWM : slice.motor2PWM) == 0);
#endif

    return host_finish();
}
