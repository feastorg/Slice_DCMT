// Host stand-in for the Arduino core: the calls the firmware makes, no more.
// A test sets the pins and the clock and reads what the firmware printed.
#pragma once
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define CHANGE 1
#define HEX 16
enum { A0 = 14, A1, A2, A3, A4, A5, A6, A7 };
typedef uint8_t byte;
typedef bool boolean;

// millis() returns hostMs and then adds hostMsStep, so a wait loop can end.
inline unsigned long hostMs = 0;
inline unsigned long hostMsStep = 0;
inline int hostLevel[22];  // what digitalRead sees, and the last digitalWrite
// The last pinMode, -1 before the first.
inline int hostMode[22] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                           -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
inline int hostAnalog[22]; // what analogRead sees
inline void (*hostBeforeWrite)() = nullptr; // before a digitalWrite or a register
inline void (*hostOnPin)(uint8_t pin, int level, int mode) = nullptr; // after a digitalWrite or pinMode
inline void (*hostIsr)() = nullptr; // of attachInterrupt()
inline bool hostMasked = false, hostIsrPending = false;
// A second interrupt, which a test calls itself or leaves pending.
inline bool hostFaultPending = false;
inline void (*hostOnFault)() = nullptr;
// A change of the pin that has the interrupt.
inline void hostEdge()
{
    if (hostMasked)
        hostIsrPending = true;
    else if (hostIsr)
        hostIsr();
}

inline unsigned long millis() { const unsigned long t = hostMs; hostMs += hostMsStep; return t; }
inline unsigned long micros() { return hostMs * 1000; }
inline void (*hostOnDelay)() = nullptr;
inline void delay(unsigned long ms)
{
    while (ms--)
    {
        hostMs++;
        if (hostOnDelay)
            hostOnDelay();
    }
}
inline void noInterrupts() { hostMasked = true; }
inline void interrupts()
{
    hostMasked = false;
    if (hostIsrPending)
    {
        hostIsrPending = false;
        hostEdge();
    }
    if (hostFaultPending)
    {
        hostFaultPending = false;
        hostOnFault();
    }
}
#define digitalPinToInterrupt(pin) (pin)
inline int hostIsrPin = -1, hostIsrMode = -1;
inline void attachInterrupt(uint8_t pin, void (*isr)(), int mode)
{
    hostIsrPin = pin;
    hostIsrMode = mode;
    hostIsr = isr;
}
inline void pinMode(uint8_t pin, uint8_t mode)
{
    hostMode[pin] = mode;
    if (hostOnPin)
        hostOnPin(pin, hostLevel[pin], mode);
}
inline void (*hostOnRead)() = nullptr;
inline int digitalRead(uint8_t pin)
{
    if (hostOnRead)
        hostOnRead();
    return hostLevel[pin];
}
inline void digitalWrite(uint8_t pin, uint8_t v)
{
    if (hostBeforeWrite)
        hostBeforeWrite();
    hostLevel[pin] = v;
    if (hostOnPin)
        hostOnPin(pin, v, hostMode[pin]);
}
inline int analogRead(uint8_t pin)
{
    return hostAnalog[pin];
}

class __FlashStringHelper;
#define F(s) reinterpret_cast<const __FlashStringHelper *>(s)
#define PSTR(s) (s)
#define PROGMEM

class String
{
public:
    String(const char *s = "") : s_(s) {}
    String(const std::string &s) : s_(s) {}
    void reserve(unsigned) {}
    unsigned length() const { return s_.size(); }
    const char *c_str() const { return s_.c_str(); }
    String &operator+=(char c) { s_ += c; return *this; }
    void trim()
    {
        while (!s_.empty() && isspace((unsigned char)s_.back())) s_.pop_back();
        while (!s_.empty() && isspace((unsigned char)s_[0])) s_.erase(0, 1);
    }
    bool equalsIgnoreCase(const char *o) const { return strcasecmp(s_.c_str(), o) == 0; }
    bool startsWith(const char *o) const { return s_.compare(0, strlen(o), o) == 0; }
    String substring(unsigned i) const { return i < s_.size() ? String(s_.substr(i)) : String(); }
    float toFloat() const { return atof(s_.c_str()); }
    long toInt() const { return atol(s_.c_str()); }

private:
    std::string s_;
};

class Print
{
public:
    virtual size_t write(uint8_t c) = 0;
    size_t write(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) write(b[i]); return n; }
    void print(const char *s) { while (*s) write((uint8_t)*s++); }
    void print(const __FlashStringHelper *s) { print(reinterpret_cast<const char *>(s)); }
    void print(const String &s) { print(s.c_str()); }
    void print(char c) { write((uint8_t)c); }
    void print(long v, int base = 10) { char b[24]; snprintf(b, sizeof b, base == HEX ? "%lX" : "%ld", v); print(b); }
    void print(int v, int base = 10) { print((long)v, base); }
    void print(unsigned v, int base = 10) { print((long)v, base); }
    void print(unsigned long v, int base = 10) { print((long)v, base); }
    void print(unsigned char v, int base = 10) { print((long)v, base); }
    void print(double v, int digits = 2)
    {
        char b[48];
        if (isnan(v))
            strcpy(b, "nan");
        else
            snprintf(b, sizeof b, "%.*f", digits, v);
        print(b);
    }
    void println() { print("\r\n"); }
    template <typename T> void println(T v) { print(v); println(); }
    template <typename T> void println(T v, int arg) { print(v, arg); println(); }
};

#define SERIAL_TX_BUFFER_SIZE 64
#define SERIAL_RX_BUFFER_SIZE 64 // holds 63 bytes; `in` is not limited
// Bytes a test puts in `in` are what the firmware reads; `out` is what it
// printed. The transmit buffer is always empty unless a test says otherwise.
class HardwareSerial : public Print
{
public:
    std::string in, out;
    int room = SERIAL_TX_BUFFER_SIZE - 1;
    using Print::write;
    size_t write(uint8_t c) override { out += (char)c; return 1; }
    void begin(unsigned long) {}
    // A byte can come right after the firmware asked for one, or read one: these may add it.
    void (*onAvailable)() = nullptr;
    void (*onRead)() = nullptr;
    int available()
    {
        const int n = (int)in.size();
        if (onAvailable)
            onAvailable();
        return n;
    }
    int availableForWrite() { return room; }
    int read()
    {
        if (in.empty())
            return -1;
        const int c = (unsigned char)in[0];
        in.erase(0, 1);
        if (onRead)
            onRead();
        return c;
    }
    operator bool() const { return true; }
};
inline HardwareSerial Serial;

#define _BV(b) (1 << (b))
// Timer1's and the pin-change interrupt's registers: a test sees each write.
struct HostRegister
{
    uint16_t value = 0;
    void operator=(uint16_t v);
    operator uint16_t() const { return value; }
};
inline void (*hostOnRegister)() = nullptr;
inline void HostRegister::operator=(uint16_t v)
{
    if (hostBeforeWrite)
        hostBeforeWrite();
    value = v;
    if (hostOnRegister)
        hostOnRegister();
}
inline HostRegister TCCR1A, TCCR1B, OCR1A, OCR1B, PCMSK0, PCMSK2, PCICR;
enum { WGM10 = 0, COM1B1 = 5, COM1A1 = 7, CS10 = 0, CS11 = 1, PCINT5 = 5, PCINT22 = 6, PCIE0 = 0, PCIE2 = 2 };
#define ISR(vector) void vector()
// The macros of Arduino.h, after every standard header.
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#undef round
#define round(x) ((x) >= 0 ? (long)((x) + 0.5) : (long)((x)-0.5))
