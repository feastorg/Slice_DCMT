// SET_SETPOINT, module major 4 (bread-crumbs-contracts#73): one 9-byte form [loop][t1:i32][t2:i32]
// that writes the named loop's setpoints only (#57). Position targets reach
// +-DCMT_POSITION_TARGET_MAX (2^24 - 1) and speed targets
// +-DCMT_SPEED_TARGET_MAX; a target out of range, an undefined loop or any
// other length refuses the whole frame. GET_SETPOINTS reads both loops back,
// and GET_STATE carries the full 32-bit encoder count, unclamped.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <DCMotorTacho.h>
#include <bread/bread_caps.h>
#include <bread/bread_version_helpers.h>
#include <bread/dcmt_ops.h>

void setup();
void loop();

static void set_mode(uint8_t mode) { host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, &mode, 1); }

static bool applied() { return host_read_ack().status == CRUMBS_ACK_APPLIED; }

static bool refused(uint8_t reason)
{
    const crumbs_ack_t a = host_read_ack();
    return a.status == CRUMBS_ACK_REFUSED && a.reason == reason;
}

static bool positions_are(int32_t p1, int32_t p2)
{
    return slice.motor1PositionSetpoint == p1 && slice.motor2PositionSetpoint == p2;
}

static bool speeds_are(int16_t s1, int16_t s2)
{
    return slice.motor1SpeedSetpoint == s1 && slice.motor2SpeedSetpoint == s2;
}

static bool read_back(int32_t p1, int32_t p2, int16_t s1, int16_t s2)
{
    dcmt_setpoints_t sp;
    return host_get_setpoints(&sp) && sp.pos_sp1 == p1 && sp.pos_sp2 == p2 && sp.spd_sp1 == s1 &&
           sp.spd_sp2 == s2;
}

static bool get_state(dcmt_state_t *s)
{
    crumbs_message_t reply;
    return host_query(DCMT_OP_GET_STATE, &reply) && dcmt_parse_state_payload(reply.data, reply.data_len, s) == 0;
}

int main()
{
    setup();
    loop();

    crumbs_message_t reply;
    bread_caps_result_t caps;
    host_check("GET_CAPS no longer advertises bit 9 (DCMT_CAP_SETPOINT_LOOP, retired)",
               host_query(BREAD_OP_GET_CAPS, &reply) && bread_caps_parse_payload(reply.data, reply.data_len, &caps) == 0 &&
                   (caps.flags & ((uint32_t)1u << 9)) == 0);
    uint8_t major = 0;
    host_check("GET_VERSION reports module major 4",
               host_query(0x00, &reply) &&
                   bread_parse_version(reply.data, reply.data_len, nullptr, &major, nullptr, nullptr) == 0 &&
                   major == 4);

    host_set_setpoint(DCMT_PID_LOOP_POSITION, 100000, -200000);
    host_check("a position target past i16 is applied", applied());
    host_check("and writes the position setpoints only", positions_are(100000, -200000) && speeds_are(0, 0));
    host_check("GET_SETPOINTS reads both loops back", read_back(100000, -200000, 0, 0));

    host_set_setpoint(DCMT_PID_LOOP_POSITION, DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX);
    host_check("the position range's ends are applied",
               applied() && positions_are(DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX));

    host_set_setpoint(DCMT_PID_LOOP_POSITION, DCMT_POSITION_TARGET_MAX + 1, 0);
    host_check("a position target past 2^24 - 1 refuses the frame UNDEFINED_VALUE and stores nothing",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) &&
                   positions_are(DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX));
    host_set_setpoint(DCMT_PID_LOOP_POSITION, 5, -DCMT_POSITION_TARGET_MAX - 1);
    host_check("one motor out of range stores nothing for the other either",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) &&
                   positions_are(DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX));

    host_set_setpoint(DCMT_PID_LOOP_POSITION, 100, 200);
    host_check("back in range", applied() && positions_are(100, 200));

    host_set_setpoint(0x03, 7, 8);
    host_check("an undefined loop is refused UNDEFINED_VALUE and changes nothing",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) && positions_are(100, 200) && speeds_are(0, 0));

    const uint8_t four[4] = {9, 0, 9, 0};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT, four, 4);
    host_check("the major-3 4-byte form is refused MALFORMED",
               refused(BREAD_REFUSE_MALFORMED) && positions_are(100, 200));
    const uint8_t five[5] = {DCMT_PID_LOOP_POSITION, 9, 0, 9, 0};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT, five, 5);
    host_check("the major-3 5-byte form is refused MALFORMED",
               refused(BREAD_REFUSE_MALFORMED) && positions_are(100, 200));
    const uint8_t ten[10] = {DCMT_PID_LOOP_POSITION, 9, 0, 0, 0, 9, 0, 0, 0, 0};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT, ten, 10);
    host_check("a 10-byte SET_SETPOINT is refused MALFORMED",
               refused(BREAD_REFUSE_MALFORMED) && positions_are(100, 200));

    // GET_STATE carries the encoder count past i16 and to the i32 extremes,
    // where major 3 clamped it to +-32767.
    dcmt_state_t s;
    host_servo_actual[0] = 1000000;
    host_servo_actual[1] = -1000000;
    loop();
    host_check("GET_STATE reports counts past i16 unclamped",
               get_state(&s) && s.pos1 == 1000000 && s.pos2 == -1000000);
    host_servo_actual[0] = INT32_MAX;
    host_servo_actual[1] = INT32_MIN;
    loop();
    host_check("and the i32 extremes, where the count wraps",
               get_state(&s) && s.pos1 == INT32_MAX && s.pos2 == INT32_MIN);
    host_servo_actual[0] = 0;
    host_servo_actual[1] = 0;
    loop();

#if DCMT_ENABLE_SPEED_LOOP
    // The regression from #57: a position target, then speed mode.
    host_set_setpoint(DCMT_PID_LOOP_POSITION, 5000, 6000);
    (void)applied();
    set_mode(DCMT_MODE_CLOSED_SPEED);
    (void)applied();
    loop();
    host_check("speed mode after a position target requests 0, not the target",
               host_tacho_requested[0] == 0 && host_tacho_requested[1] == 0);

    set_mode(DCMT_MODE_OPEN_LOOP);
    (void)applied();
    loop();
    host_set_setpoint(DCMT_PID_LOOP_SPEED, 60, -45);
    host_check("the speed form writes the speed setpoints only",
               applied() && speeds_are(60, -45) && positions_are(5000, 6000));
    host_check("GET_SETPOINTS reads the speed setpoints back too", read_back(5000, 6000, 60, -45));
    host_set_setpoint(DCMT_PID_LOOP_SPEED, DCMT_SPEED_TARGET_MAX + 1, 0);
    host_check("a speed target past 32767 is refused UNDEFINED_VALUE and stores nothing",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) && speeds_are(60, -45));
    host_set_setpoint(DCMT_PID_LOOP_SPEED, 0, -DCMT_SPEED_TARGET_MAX - 1);
    host_check("and so is one below -32767, the speed sentinel",
               refused(BREAD_REFUSE_UNDEFINED_VALUE) && speeds_are(60, -45));
    set_mode(DCMT_MODE_CLOSED_SPEED);
    (void)applied();
    loop();
    host_check("speed mode then requests the speed setpoints",
               host_tacho_requested[0] == 60 && host_tacho_requested[1] == -45);

    // A speed target leaves the post-hold position follow running; a
    // position target ends it.
    holdResyncMask = HOLD_RESYNC_M1 | HOLD_RESYNC_M2;
    host_set_setpoint(DCMT_PID_LOOP_SPEED, 30, 30);
    host_check("a speed target keeps the post-hold follow",
               applied() && holdResyncMask == (HOLD_RESYNC_M1 | HOLD_RESYNC_M2));
    host_set_setpoint(DCMT_PID_LOOP_POSITION, 1, 2);
    host_check("a position target ends it", applied() && holdResyncMask == 0);
#else
    host_set_setpoint(DCMT_PID_LOOP_SPEED, 60, 60);
    host_check("the speed form is refused NOT_BUILT without the speed loop",
               refused(BREAD_REFUSE_NOT_BUILT) && speeds_are(0, 0) && positions_are(100, 200));
    holdResyncMask = HOLD_RESYNC_M1 | HOLD_RESYNC_M2;
    host_set_setpoint(DCMT_PID_LOOP_POSITION, 1, 2);
    host_check("a position target ends the post-hold follow", applied() && holdResyncMask == 0);
#endif

    return host_finish();
}
