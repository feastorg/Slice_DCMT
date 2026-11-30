// #126: the speed loop drives up to DCMT_SPEED_MAX_PWM, position moves keep
// DCMT_SERVO_MAX_PWM. Both loops share one DCMotorServo per motor, so the
// limit is set on each mode transition. A build without the speed loop keeps
// DCMT_SERVO_MAX_PWM throughout.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <bread/dcmt_ops.h>

void setup();
void loop();

static void passes(int n)
{
    for (int i = 0; i < n; i++)
        loop();
}

static void set_mode(uint8_t mode)
{
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, &mode, 1);
    (void)host_read_ack();
    passes(2);
}

static bool limit_is(int m) { return host_servo_max_pwm[0] == m && host_servo_max_pwm[1] == m; }

int main()
{
    setup();
    passes(2);
    host_check("setup() gives both servos DCMT_SERVO_MAX_PWM", limit_is(DCMT_SERVO_MAX_PWM));

#if DCMT_ENABLE_SPEED_LOOP
    host_check("the speed loop's default cap is 255", DCMT_SPEED_MAX_PWM == 255);
    set_mode(DCMT_MODE_CLOSED_SPEED);
    host_check("speed mode sets both servos to DCMT_SPEED_MAX_PWM", limit_is(DCMT_SPEED_MAX_PWM));
    set_mode(DCMT_MODE_CLOSED_POSITION);
    host_check("position mode restores DCMT_SERVO_MAX_PWM", limit_is(DCMT_SERVO_MAX_PWM));
    set_mode(DCMT_MODE_CLOSED_SPEED);
    host_check("speed mode again sets DCMT_SPEED_MAX_PWM", limit_is(DCMT_SPEED_MAX_PWM));
    set_mode(DCMT_MODE_OPEN_LOOP);
    host_check("open loop restores DCMT_SERVO_MAX_PWM", limit_is(DCMT_SERVO_MAX_PWM));
#else
    set_mode(DCMT_MODE_CLOSED_POSITION);
    host_check("without the speed loop, position mode keeps DCMT_SERVO_MAX_PWM", limit_is(DCMT_SERVO_MAX_PWM));
#endif
    return host_finish();
}
