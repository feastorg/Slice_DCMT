// Host stand-in for the Arduino core: the calls the firmware makes, no more.
// Time, pins and the serial port are defined in host.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include <string>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

unsigned long millis();
void noInterrupts();
void interrupts();
int digitalRead(uint8_t pin);
void digitalWrite(uint8_t pin, uint8_t val);
void pinMode(uint8_t pin, uint8_t mode);
inline void analogWrite(uint8_t, int) {}
// analogRead() returns host_analog_value[pin], which a test sets, and counts
// the read in host_analog_reads[pin]. analogReference() records its mode in
// host_analog_reference, -1 until called. VDD is the megaAVR core's name.
#define DEFAULT 1
#define VDD 0x10
extern int host_analog_value[32];
extern int host_analog_reads[32];
extern int host_analog_reference;
int analogRead(uint8_t pin);
void analogReference(uint8_t mode);

template <typename T, typename L, typename H>
inline T constrain(T x, L lo, H hi) { return x < lo ? lo : (x > hi ? hi : x); }

#define F(s) (s)
#define HEX 16
#define PSTR(s) (s)
#define PROGMEM
typedef const char *PGM_P;
typedef char __FlashStringHelper;
#define strncmp_P strncmp
#define strlen_P strlen
#define strcmp_P strcmp

// main.cpp includes <avr/wdt.h> only on AVR builds; host builds get it here.
#include <avr/wdt.h>

// Everything printed is appended to out, so a test can read the replies.
class Print
{
public:
    std::string out;
    void print(const char *s) { out += s; }
    void print(char c) { out += c; }
    void println(const char *s) { out += s; out += "\n"; }
    void println() { out += "\n"; }
    template <typename T> void print(T v) { out += std::to_string(v); }
    template <typename T> void println(T v) { out += std::to_string(v); out += "\n"; }
    template <typename T> void print(T v, int) { out += std::to_string(v); }
    template <typename T> void println(T v, int) { out += std::to_string(v); out += "\n"; }
};

// The motor build links the real DCMotorServo, whose debug helpers build
// Strings. Only what they use.
class String
{
public:
    std::string s;
    String(const char *c = "") : s(c) {}
    String(int v) : s(std::to_string(v)) {}
    String(unsigned int v) : s(std::to_string(v)) {}
    String(long v) : s(std::to_string(v)) {}
    String(double v, int = 2) : s(std::to_string(v)) {}
    String &operator+=(const String &o) { s += o.s; return *this; }
    friend String operator+(String a, const String &b) { return a += b; }
};

// Bytes a test appends to in are what the firmware reads. The board's buffer
// holds 63 bytes; in is not limited.
#define SERIAL_RX_BUFFER_SIZE 64
class HardwareSerial : public Print
{
public:
    std::string in;
    void begin(unsigned long) {}
    // A byte can come right after the firmware asked: onAvailable may add it.
    void (*onAvailable)() = nullptr;
    int available()
    {
        const int n = (int)in.size();
        if (onAvailable)
            onAvailable();
        return n;
    }
    int read()
    {
        if (in.empty())
            return -1;
        int c = (unsigned char)in[0];
        in.erase(0, 1);
        return c;
    }
};
extern HardwareSerial Serial;

enum { A0 = 14, A1, A2, A3, A4, A5, A6, A7 };
