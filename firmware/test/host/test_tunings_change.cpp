// #119: the motor loop copies its tunings only when a writer has changed
// them. Each writer (SET_PID position and speed, SET_SPEED_FF, serial
// PIDPOS=, PIDSPEED= and SPEEDFF=) must still reach the running loop: the
// gains change while the loop is already in that mode, after it has cached
// the old ones.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <DCMotorTacho.h>
#include <bread/dcmt_ops.h>
#include <math.h>
#include <string>

void setup();
void loop();

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void passes(int n)
{
    for (int i = 0; i < n; i++)
        loop();
}

static void serial(const char *line)
{
    Serial.out.clear();
    Serial.in += line;
    Serial.in += "\n";
    loop();
}

// SET_PID with the same gains (x1000) for both motors.
static void set_pid(uint8_t which, uint16_t kp, uint16_t ki, uint16_t kd)
{
    uint8_t p[13] = {which};
    put16(p + 1, kp);
    put16(p + 3, ki);
    put16(p + 5, kd);
    put16(p + 7, kp);
    put16(p + 9, ki);
    put16(p + 11, kd);
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_PID, p, 13);
    (void)host_read_ack();
}

static void set_mode(uint8_t mode)
{
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, &mode, 1);
    (void)host_read_ack();
}

static bool near(double a, double b) { return fabs(a - b) < 1e-4; }

static bool servo_gains(double kp, double ki, double kd)
{
    for (int m = 0; m < 2; m++)
        if (!near(host_servo_tunings[m][0], kp) || !near(host_servo_tunings[m][1], ki) ||
            !near(host_servo_tunings[m][2], kd))
            return false;
    return true;
}

#if DCMT_ENABLE_SPEED_LOOP
static bool tacho_gains(double kp, double ki)
{
    return near(host_tacho_tunings[0][0], kp) && near(host_tacho_tunings[0][1], ki) &&
           near(host_tacho_tunings[1][0], kp) && near(host_tacho_tunings[1][1], ki);
}

static bool tacho_static(double s) { return near(host_tacho_ff[0][0], s) && near(host_tacho_ff[1][0], s); }
#endif

int main()
{
    setup();

    // Position mode: run long enough to cache the gains, then change them.
    set_mode(DCMT_MODE_CLOSED_POSITION);
    passes(5);
    set_pid(DCMT_PID_LOOP_POSITION, 200, 30, 40);
    passes(3);
    host_check("SET_PID position in position mode reaches both servos", servo_gains(0.2, 0.03, 0.04));
    serial("PIDPOS=0.25,0.035,0.045");
    passes(3);
    host_check("serial PIDPOS= in position mode reaches both servos", servo_gains(0.25, 0.035, 0.045));

#if DCMT_ENABLE_SPEED_LOOP
    // Speed mode: the same, for the gains and the feedforward.
    set_mode(DCMT_MODE_CLOSED_SPEED);
    passes(5);
    set_pid(DCMT_PID_LOOP_SPEED, 700, 3200, 0);
    passes(3);
    host_check("SET_PID speed in speed mode reaches both tachos", tacho_gains(0.7, 3.2));
    serial("PIDSPEED=0.8,3.4,0");
    passes(3);
    host_check("serial PIDSPEED= in speed mode reaches both tachos", tacho_gains(0.8, 3.4));
    serial("SPEEDFF=9,1.8,20,9,1.8,20");
    passes(3);
    host_check("serial SPEEDFF= in speed mode reaches both tachos", tacho_static(9));
#endif
    return host_finish();
}
