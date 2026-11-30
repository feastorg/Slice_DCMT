// Host stand-in for the Encoder library: a count a test can set. constructed
// counts the Encoder objects built, so a test can check that a port built
// without one (DCMT_INPUT_NONE) claims no pins. pin1 and pin2 are the pins
// in the order the firmware passed them, which sets the count direction.
#pragma once
#include <stdint.h>

class Encoder
{
public:
    Encoder(uint8_t p1, uint8_t p2) : pin1(p1), pin2(p2) { constructed++; }
    int32_t read() { return count; }
    void write(int32_t n) { count = n; }

    uint8_t pin1, pin2;
    int32_t count = 0;
    static inline int constructed = 0;
};
