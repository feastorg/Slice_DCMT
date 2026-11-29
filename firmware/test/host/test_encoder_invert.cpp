// DCMT_PORTn_ENCODER_INVERT (#124): an inverted port hands its Encoder the
// two pins in swapped order, which reverses the count, and the build says so
// on serial at boot and in READ. A port left at 0 keeps the pin order and
// prints nothing extra. Built for the default envs (neither port inverted)
// and for the *_inv envs (one port inverted each).
#include "host.h"
#include "globals.h"
#include <Encoder.h>
#include <cstdio>
#include <string>

void setup();
void loop();
extern Encoder motor1Encoder;
extern Encoder motor2Encoder;

static bool has(const std::string &s, const char *what) { return s.find(what) != std::string::npos; }

static std::string serial(const char *line)
{
    Serial.out.clear();
    Serial.in = line;
    loop();
    return Serial.out;
}

int main()
{
    setup();
    const std::string boot = Serial.out;
    loop();

    printf("     port 1 pins %u,%u (invert %d), port 2 pins %u,%u (invert %d)\n", motor1Encoder.pin1,
           motor1Encoder.pin2, DCMT_PORT1_ENCODER_INVERT, motor2Encoder.pin1, motor2Encoder.pin2,
           DCMT_PORT2_ENCODER_INVERT);

#if DCMT_PORT1_ENCODER_INVERT
    host_check("port 1 inverted: its Encoder gets the pins swapped",
               motor1Encoder.pin1 == MOTOR1_ENCODER_PIN2 && motor1Encoder.pin2 == MOTOR1_ENCODER_PIN1);
#else
    host_check("port 1 not inverted: its Encoder gets the pins in order",
               motor1Encoder.pin1 == MOTOR1_ENCODER_PIN1 && motor1Encoder.pin2 == MOTOR1_ENCODER_PIN2);
#endif
#if DCMT_PORT2_ENCODER_INVERT
    host_check("port 2 inverted: its Encoder gets the pins swapped",
               motor2Encoder.pin1 == MOTOR2_ENCODER_PIN2 && motor2Encoder.pin2 == MOTOR2_ENCODER_PIN1);
#else
    host_check("port 2 not inverted: its Encoder gets the pins in order",
               motor2Encoder.pin1 == MOTOR2_ENCODER_PIN1 && motor2Encoder.pin2 == MOTOR2_ENCODER_PIN2);
#endif

    const bool boot1 = has(boot, "ENC1: inverted");
    const bool boot2 = has(boot, "ENC2: inverted");
    host_check("boot names port 1 as inverted exactly when it is", boot1 == (DCMT_PORT1_ENCODER_INVERT == 1));
    host_check("boot names port 2 as inverted exactly when it is", boot2 == (DCMT_PORT2_ENCODER_INVERT == 1));

    const std::string read = serial("READ\n");
    host_check("READ answers with the state line", has(read, "Mode:") && has(read, "FAULT:0x"));
    host_check("READ marks port 1 exactly when it is inverted", has(read, ", ENC1:INV") == (DCMT_PORT1_ENCODER_INVERT == 1));
    host_check("READ marks port 2 exactly when it is inverted", has(read, ", ENC2:INV") == (DCMT_PORT2_ENCODER_INVERT == 1));
    host_check("READ still ends its line", !read.empty() && read.back() == '\n');

    return host_finish();
}
