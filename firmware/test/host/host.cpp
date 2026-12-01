#include "host.h"
#include "globals.h"
#include <crumbs_message_helpers.h>
#include <cstdio>

HardwareSerial Serial;

unsigned long host_now = 0;
int host_estop_level = HIGH;
crumbs_context_t *host_ctx = nullptr;

unsigned long millis() { return host_now; }
void noInterrupts() {}
void interrupts() {}
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}

int host_analog_value[32] = {0};
int host_analog_reads[32] = {0};
int host_analog_reference = -1;

int analogRead(uint8_t pin)
{
    host_analog_reads[pin]++;
    return host_analog_value[pin];
}

void analogReference(uint8_t mode) { host_analog_reference = mode; }

int digitalRead(uint8_t pin)
{
    host_now++;
    return pin == ESTOP ? host_estop_level : LOW;
}

extern "C" void crumbs_arduino_init_peripheral(crumbs_context_t *ctx, uint8_t address)
{
    crumbs_init(ctx, CRUMBS_ROLE_PERIPHERAL, address);
    host_ctx = ctx;
}

void host_send(uint8_t type_id, uint8_t opcode, const uint8_t *data, uint8_t len)
{
    crumbs_message_t m;
    crumbs_msg_init(&m, type_id, opcode);
    for (uint8_t i = 0; i < len; i++)
        m.data[i] = data[i];
    m.data_len = len;
    uint8_t buf[CRUMBS_MESSAGE_MAX_SIZE];
    size_t n = crumbs_encode_message(&m, buf, sizeof buf);
    crumbs_peripheral_handle_receive(host_ctx, buf, n);
}

bool host_query(uint8_t opcode, crumbs_message_t *reply)
{
    host_send(CRUMBS_TYPE_ID_ANY, CRUMBS_CMD_SET_REPLY, &opcode, 1);
    uint8_t out[CRUMBS_MESSAGE_MAX_SIZE];
    size_t n = 0;
    crumbs_peripheral_build_reply(host_ctx, out, sizeof out, &n);
    return n > 0 && crumbs_decode_message(out, n, reply, nullptr) == 0;
}

void host_set_setpoint(uint8_t loop, int32_t target1, int32_t target2)
{
    crumbs_message_t m;
    dcmt_set_setpoint_t v;
    v.loop = loop;
    v.target1 = target1;
    v.target2 = target2;
    crumbs_msg_init(&m, DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT);
    (void)dcmt_set_setpoint_pack(&m, &v);
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT, m.data, m.data_len);
}

bool host_get_setpoints(dcmt_setpoints_t *out)
{
    crumbs_message_t reply;
    return host_query(DCMT_OP_GET_SETPOINTS, &reply) &&
           dcmt_parse_setpoints_payload(reply.data, reply.data_len, out) == 0;
}

crumbs_ack_t host_read_ack()
{
    crumbs_message_t reply;
    crumbs_ack_t a = {};
    if (host_query(CRUMBS_CMD_GET_ACK, &reply))
        crumbs_ack_decode(&reply, &a);
    return a;
}

static int fails = 0;

void host_check(const char *what, bool ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        fails++;
}

int host_finish()
{
    printf("%d failed\n", fails);
    return fails ? 1 : 0;
}

void host_set_modes(uint8_t mode1, uint8_t mode2)
{
    const uint8_t p[2] = {mode1, mode2};
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_MODE, p, 2);
}
