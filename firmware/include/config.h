#ifndef CONFIG_H
#define CONFIG_H

// Hardware generation has no default: it selects the motor pin map, and a
// wrong guess drives the motors through the wrong pins (#17).
#ifndef DCMT_HW_GEN
#error "DCMT_HW_GEN is not set: build a gen* env from firmware/platformio.ini, e.g. pio run -e gen2_nano"
#endif

// What each encoder header carries, per port: port 1 feeds motor 1, port 2
// motor 2. ENCODER (the default) builds the quadrature encoder; NONE builds
// nothing on that port's pins, and the motor's position reads 0, as an empty
// encoder header reads today. ANALOG builds no encoder either, and reads
// both of the port's pins as analog inputs (GET_INPUTS, analog_inputs.h).
// The *_noenc envs set both ports to NONE; the *_analog1 envs set port 1 to
// ANALOG and port 2 to NONE.
// Override with build flags: -DDCMT_PORT1_INPUT=DCMT_INPUT_NONE
// No value is 0: a misspelt name reads as 0 in #if, and must hit the
// #error below rather than quietly build a port as NONE.
#define DCMT_INPUT_NONE 1
#define DCMT_INPUT_ENCODER 2
#define DCMT_INPUT_ANALOG 3
#ifndef DCMT_PORT1_INPUT
#define DCMT_PORT1_INPUT DCMT_INPUT_ENCODER
#endif
#ifndef DCMT_PORT2_INPUT
#define DCMT_PORT2_INPUT DCMT_INPUT_ENCODER
#endif
#if (DCMT_PORT1_INPUT != DCMT_INPUT_NONE && DCMT_PORT1_INPUT != DCMT_INPUT_ENCODER && \
     DCMT_PORT1_INPUT != DCMT_INPUT_ANALOG) ||                                       \
    (DCMT_PORT2_INPUT != DCMT_INPUT_NONE && DCMT_PORT2_INPUT != DCMT_INPUT_ENCODER && \
     DCMT_PORT2_INPUT != DCMT_INPUT_ANALOG)
#error "DCMT_PORT1_INPUT and DCMT_PORT2_INPUT take DCMT_INPUT_ENCODER, DCMT_INPUT_NONE or DCMT_INPUT_ANALOG"
#endif

// Encoder direction, per port (#124). 1 swaps the two pins handed to that
// port's Encoder, so the count runs the other way: the same as swapping the
// A and B wires at the header, for a harness that counts against the drive.
// A build with either set says so on serial at boot and in READ.
// Override with build flags: -DDCMT_PORT1_ENCODER_INVERT=1
#ifndef DCMT_PORT1_ENCODER_INVERT
#define DCMT_PORT1_ENCODER_INVERT 0
#endif
#ifndef DCMT_PORT2_ENCODER_INVERT
#define DCMT_PORT2_ENCODER_INVERT 0
#endif
#if (DCMT_PORT1_ENCODER_INVERT != 0 && DCMT_PORT1_ENCODER_INVERT != 1) || \
    (DCMT_PORT2_ENCODER_INVERT != 0 && DCMT_PORT2_ENCODER_INVERT != 1)
#error "DCMT_PORT1_ENCODER_INVERT and DCMT_PORT2_ENCODER_INVERT take 0 or 1"
#endif
#if (DCMT_PORT1_ENCODER_INVERT && DCMT_PORT1_INPUT != DCMT_INPUT_ENCODER) || \
    (DCMT_PORT2_ENCODER_INVERT && DCMT_PORT2_INPUT != DCMT_INPUT_ENCODER)
#error "DCMT_PORTn_ENCODER_INVERT needs that port built as DCMT_INPUT_ENCODER"
#endif

// Built when either port is ANALOG: the analog reader, GET_INPUTS and
// DCMT_CAP_INPUTS. Without it, GET_INPUTS has no reply handler.
#define DCMT_HAS_ANALOG_INPUTS \
    (DCMT_PORT1_INPUT == DCMT_INPUT_ANALOG || DCMT_PORT2_INPUT == DCMT_INPUT_ANALOG)

// Each motor has its own control mode (module major 5, bread-crumbs-contracts#88),
// and a motor can run closed loop only when its port carries an encoder.
// Closed loop is built when either port does. A build with no encoder is
// open loop only: GET_CAPS reports level 1, and the closed-loop modes,
// setpoints and gains are refused BREAD_REFUSE_NOT_BUILT.
#define DCMT_M1_HAS_ENCODER (DCMT_PORT1_INPUT == DCMT_INPUT_ENCODER)
#define DCMT_M2_HAS_ENCODER (DCMT_PORT2_INPUT == DCMT_INPUT_ENCODER)
#define DCMT_HAS_POSITION_LOOP (DCMT_M1_HAS_ENCODER || DCMT_M2_HAS_ENCODER)

// Speed-loop default is based on MCU family:
// - classic Nano (AVR) -> disabled by default
// - Nano Every (megaAVR) -> enabled by default
// and on at least one port carrying an encoder.
// Override with build flag: -DDCMT_ENABLE_SPEED_LOOP=0/1
#ifndef DCMT_ENABLE_SPEED_LOOP
#if DCMT_HAS_POSITION_LOOP && (defined(ARDUINO_ARCH_MEGAAVR) || defined(ARDUINO_AVR_NANO_EVERY))
#define DCMT_ENABLE_SPEED_LOOP 1
#else
#define DCMT_ENABLE_SPEED_LOOP 0
#endif
#endif
#if DCMT_ENABLE_SPEED_LOOP && !DCMT_HAS_POSITION_LOOP
#error "DCMT_ENABLE_SPEED_LOOP needs an encoder on at least one port"
#endif

// Bus address is independent of hardware generation.
// Override with a build flag: -DI2C_ADR=<addr>
#ifndef I2C_ADR
#define I2C_ADR 21
#endif

#ifdef SLICE_DEBUG

#define SLICE_DEBUG_PRINT(...) \
    Serial.print(__VA_ARGS__)

#define SLICE_DEBUG_PRINTLN(...) \
    Serial.println(__VA_ARGS__)

#else
#define SLICE_DEBUG_PRINT(...)
#define SLICE_DEBUG_PRINTLN(...)
#endif

#endif // CONFIG_H
