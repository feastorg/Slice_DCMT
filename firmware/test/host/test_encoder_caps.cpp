// DCMT_CAP_ENCODER_M1/M2 (contracts#87): GET_CAPS sets each motor's bit
// exactly when its header is built as an encoder (DCMT_PORTn_INPUT), closed
// loop or not, and a port built NONE or ANALOG reads position 0 while the
// other counts. Built for every env set, including the port-2-only build
// (PORT1 NONE, PORT2 ENCODER) that advertises M2 alone.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <Encoder.h>
#include <bread/bread_caps.h>
#include <bread/dcmt_ops.h>
#include <cstdio>

void setup();
void loop();
#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
extern Encoder motor1Encoder;
#endif
#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
extern Encoder motor2Encoder;
#endif

int main()
{
    setup();
    loop();

    crumbs_message_t reply;
    bread_caps_result_t caps = {};
    const bool got =
        host_query(BREAD_OP_GET_CAPS, &reply) && bread_caps_parse_payload(reply.data, reply.data_len, &caps) == 0;
    printf("     GET_CAPS flags 0x%05lX (port 1 input %d, port 2 input %d)\n", (unsigned long)caps.flags,
           DCMT_PORT1_INPUT, DCMT_PORT2_INPUT);
    host_check("GET_CAPS answers", got);

    const bool m1_bit = (caps.flags & DCMT_CAP_ENCODER_M1) != 0;
    const bool m2_bit = (caps.flags & DCMT_CAP_ENCODER_M2) != 0;
    host_check("DCMT_CAP_ENCODER_M1 is set exactly when port 1 is an encoder",
               m1_bit == (DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER));
    host_check("DCMT_CAP_ENCODER_M2 is set exactly when port 2 is an encoder",
               m2_bit == (DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER));

    // The encoder callbacks the firmware handed each servo: an encoder port
    // reads its count, any other port reads 0 whatever the other one counts.
#if DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER
    motor1Encoder.count = 123456;
#endif
#if DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER
    motor2Encoder.count = -654321;
#endif
    const long r1 = host_servo[0]->readEncoder();
    const long r2 = host_servo[1]->readEncoder();
    printf("     encoder reads: motor 1 %ld, motor 2 %ld\n", r1, r2);
    host_check("motor 1 reads its count if an encoder, else 0",
               r1 == ((DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER) ? 123456 : 0));
    host_check("motor 2 reads its count if an encoder, else 0",
               r2 == ((DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER) ? -654321 : 0));

    return host_finish();
}
