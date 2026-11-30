// A hold past +-32767 counts holds where the shaft is (bread-crumbs-contracts#73). Under module
// major 3 every hold path stored the position clamped to i16 as the
// setpoint, so past 32767 counts a brake release after an e-stop in
// position mode drove the shaft back to 32767. Now the setpoint is the full
// 32-bit count, it follows the encoder while the hold's brake stays on, and
// GET_SETPOINTS reports it.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <bread/dcmt_ops.h>

#if !DCMT_HAS_POSITION_LOOP
#error "test_hold_past_i16 needs the position loop"
#endif

void setup();
void loop();

static void set_mode(uint8_t mode) { host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, &mode, 1); }

static void brake(uint8_t b1, uint8_t b2)
{
    const uint8_t p[2] = {b1, b2};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_BRAKE, p, 2);
}

static bool applied() { return host_read_ack().status == CRUMBS_ACK_APPLIED; }

static bool setpoints_are(int32_t p1, int32_t p2)
{
    dcmt_setpoints_t sp;
    return host_get_setpoints(&sp) && sp.pos_sp1 == p1 && sp.pos_sp2 == p2;
}

int main()
{
    setup();
    loop();

    // Position mode, the shafts far past i16 and at their targets.
    host_servo_actual[0] = 100000;
    host_servo_actual[1] = -70000;
    host_set_setpoint(DCMT_PID_LOOP_POSITION, 100000, -70000);
    host_check("position targets past i16 are applied", applied());
    set_mode(DCMT_MODE_CLOSED_POSITION);
    host_check("position mode is applied", applied());
    brake(0, 0);
    host_check("the brakes release", applied());
    loop();
    host_check("the servos run to the targets as sent",
               host_servo[0]->target == 100000 && host_servo[1]->target == -70000);

    // An e-stop press while the shafts are elsewhere.
    host_servo_actual[0] = 100250;
    host_servo_actual[1] = -70400;
    host_estop_level = LOW;
    loop();
    host_check("the press moves the position setpoints to the full counts, not 32767",
               setpoints_are(100250, -70400));

    // Pushed by hand while held: the setpoints follow.
    host_servo_actual[0] = 100900;
    host_servo_actual[1] = -71000;
    loop();
    host_check("they follow the encoders while held", setpoints_are(100900, -71000));

    // Release the e-stop (debounced), then the brakes.
    host_estop_level = HIGH;
    loop();
    host_now += 30;
    loop();
    brake(0, 0);
    host_check("the brake release after the e-stop is applied", applied());
    loop();
    host_check("and the servos hold where the shafts are, not at 32767",
               host_servo[0]->target == 100900 && host_servo[1]->target == -71000);
    host_check("GET_SETPOINTS says the same", setpoints_are(100900, -71000));

    return host_finish();
}
