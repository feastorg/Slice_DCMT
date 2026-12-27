// Slice_DCMT, G3: a sketch for the bench, for steps 11 to 16 of docs/testing.md. Not for a
// G1 or G2 board. One motor at a time, by the names on the board: MOT 1 is at J5, MOT 2 at J7.
//
// Serial, 115200 baud, single characters:
//   1, 2   which motor the next keys mean; only while none is driven
//   f, r   brakes it for 2 s, then it is ready at 0 %: forward (M+ is plus) or reverse
//   q, h   ramps up to a quarter or half; only when ready, and never down
//   x, 0   PWM 0 and BRAKE LOW, at any time: a motor that was on brakes
//   HANG   hangs the sketch, to test the watchdog
// Every second, and after each of these, it prints the inputs, the pins of that motor, and
// what it does: off, brake, wait, or the duty. STOP and FAULT come behind it.
//   D2=1 A0=1 A1=1 A2=1 A3=1 A6=0 A7=9 D6=1 D13=1 D10=25% D11=1 D12=0 MOT1=-25%
#include <Arduino.h>
#include <avr/wdt.h>
#include <bread_slice_core.h>
#include <bsc_status_led.h>

static const uint8_t ESTOP_PIN = 2;
static const uint8_t FAULT1 = 13, FAULT2 = 6; // LOW = fault

struct Motor
{
    uint8_t pwm, dir, brake; // PWM is OC1B for MOT 1, OC1A for MOT 2
};
static const Motor motors[2] = {{10, 11, 12}, {9, 7, 8}};

static const int FULL = 255; // Timer1 up and down, 8 bits, at 490 Hz: as analogWrite()
static const unsigned long RAMP_US = 5000000UL / FULL; // per count: 5 s for the full range
static const unsigned long WAIT_MS = 2000;
static const unsigned long PRINT_MS = 1000;
static const unsigned long RX_IDLE_MS = 100;

static bsc::EStop estop(ESTOP_PIN, bsc::EStop::NoPullUp);
static bsc::StatusLed statusLed;
static volatile bool stopEdge = false, faultEdge = false; // since the last pass
static uint8_t mot = 0;          // the index in motors[]
static int8_t direction = 0;     // 1 forward, -1 reverse, 0 none
static int duty = 0, target = 0; // in counts of FULL
static unsigned long brakedAt = 0;

// Takes both PWM pins from Timer1, which leaves them LOW. BRAKE stays as it is: LOW at a
// motor that was on, which brakes it, and HIGH at one that never was. Also from the interrupts.
static void pwmOff()
{
    TCCR1A = _BV(WGM10);
}

static void stop()
{
    pwmOff();
    direction = 0;
    duty = target = 0;
}

static void onStopChange()
{
    stopEdge = true;
    pwmOff();
}

// A fault can be over before this runs: every change means that there was one. Either motor's
// stops both, as a stop does.
static void onFaultChange()
{
    faultEdge = true;
    pwmOff();
}
ISR(PCINT0_vect) { onFaultChange(); } // D13
ISR(PCINT2_vect) { onFaultChange(); } // D6

static void writeDuty()
{
    noInterrupts();
    if (mot == 0)
        OCR1B = duty;
    else
        OCR1A = duty;
    interrupts();
}

// Only at duty 0. Both sides of the motor are then at the same supply, plus or minus: it brakes.
static void start(int8_t to)
{
    direction = to;
    writeDuty();
    // Timer1 takes the new duty at its next TOP, and until then its output is what it was
    // when it was last connected. So the driver is off for the first two periods.
    digitalWrite(motors[mot].brake, HIGH);
    digitalWrite(motors[mot].dir, to > 0 ? LOW : HIGH);
    noInterrupts();
    if (!stopEdge && !faultEdge)
        TCCR1A = _BV(mot == 0 ? COM1B1 : COM1A1) | _BV(WGM10);
    interrupts();
    delay(6);
    digitalWrite(motors[mot].brake, LOW);
    brakedAt = millis();
}

static bool ready()
{
    return direction && millis() - brakedAt >= WAIT_MS;
}

static void ramp()
{
    static unsigned long last = 0;
    const unsigned long now = micros();
    if (duty >= target)
        last = now;
    else if (now - last >= RAMP_US)
    {
        last += RAMP_US;
        duty++;
        writeDuty();
    }
}

static void command(char c, bool &fault)
{
    static uint8_t hang = 0;
    hang = c == "HANG"[hang] ? hang + 1 : c == 'H';
    if (hang == 4)
        for (;;)
        {
        }
    switch (c)
    {
    case '1':
    case '2':
        if (target == 0 && mot != c - '1')
        {
            stop();
            mot = c - '1';
        }
        break;
    case 'f':
    case 'r':
        if (target == 0)
        {
            fault = false;
            start(c == 'f' ? 1 : -1);
        }
        break;
    case 'q':
    case 'h':
    {
        // Never down: a motor that turns faster than its duty pumps its supply up.
        const int to = c == 'q' ? (FULL + 2) / 4 : (FULL + 1) / 2;
        if (ready() && to > target)
            target = to;
        break;
    }
    case 'x':
    case '0':
        stop();
        break;
    }
}

// The line that goes out, as far as the transmit buffer has room, so printing never waits.
static struct Line : Print
{
    char text[112];
    uint8_t len = 0, sent = 0;
    using Print::write;
    size_t write(uint8_t c) override
    {
        if (len == sizeof text)
            return 0;
        text[len++] = c;
        return 1;
    }
} line;

static void item(uint8_t name, int value)
{
    line.print(name < A0 ? 'D' : 'A');
    line.print(name < A0 ? name : name - A0);
    line.print('=');
    line.print(value);
    line.print(' ');
}

static void formatState(bool stopped, bool fault)
{
    line.len = line.sent = 0;
    item(ESTOP_PIN, digitalRead(ESTOP_PIN));
    for (uint8_t pin = A0; pin <= A3; pin++)
        item(pin, digitalRead(pin));
    item(A6, analogRead(A6));
    item(A7, analogRead(A7));
    item(FAULT2, digitalRead(FAULT2));
    item(FAULT1, digitalRead(FAULT1));
    const Motor &m = motors[mot];
    const bool connected = TCCR1A & _BV(mot == 0 ? COM1B1 : COM1A1);
    line.print('D');
    line.print(m.pwm);
    line.print('=');
    line.print(connected ? (int)((mot == 0 ? OCR1B : OCR1A) * 100L / FULL) : 0);
    line.print(F("% "));
    item(m.dir, digitalRead(m.dir));
    item(m.brake, digitalRead(m.brake));
    line.print(F("MOT"));
    line.print(mot + 1);
    line.print('=');
    if (ready())
    {
        line.print(direction > 0 ? '+' : '-');
        line.print((int)(duty * 100L / FULL));
        line.print('%');
    }
    else
        line.print(direction ? F("wait") : digitalRead(m.brake) ? F("off") : F("brake"));
    if (stopped)
        line.print(F(" STOP"));
    if (fault)
        line.print(F(" FAULT"));
    line.println();
}

static void outputAt(uint8_t pin, uint8_t level)
{
    digitalWrite(pin, level);
    pinMode(pin, OUTPUT);
}

void setup()
{
    // The flag of a watchdog reset keeps the watchdog on, at 16 ms, whatever
    // wdt_disable() does. Without a bootloader nothing else clears it.
    MCUSR = 0;
    wdt_disable();
    for (const Motor &m : motors)
    {
        outputAt(m.brake, HIGH);
        outputAt(m.pwm, LOW);
        outputAt(m.dir, LOW);
    }
    pinMode(FAULT2, INPUT);
    pinMode(FAULT1, INPUT); // the boot loader can leave D13 an output
    for (uint8_t pin = A0; pin <= A3; pin++)
        pinMode(pin, INPUT_PULLUP);
    TCCR1A = _BV(WGM10); // up to 255 and down again, the pins not connected
    TCCR1B = _BV(CS11) | _BV(CS10);
    estop.begin();
    statusLed.begin();
    statusLed.set(bsc::StatusLed::Boot);
    Serial.begin(115200);
    bsc::bootWait(estop, 1000, [](bsc::EStop::Event) {}); // nothing is on yet
    attachInterrupt(digitalPinToInterrupt(ESTOP_PIN), onStopChange, CHANGE);
    PCMSK0 = _BV(PCINT5);  // D13
    PCMSK2 = _BV(PCINT22); // D6
    PCICR = _BV(PCIE0) | _BV(PCIE2);
    wdt_enable(WDTO_250MS);
}

void loop()
{
    wdt_reset();
    const unsigned long now = millis();

    noInterrupts();
    const bool stopSeen = stopEdge, faultSeen = faultEdge;
    stopEdge = faultEdge = false;
    interrupts();
    estop.update(stopSeen || digitalRead(ESTOP_PIN) == LOW, now);
    const bool stopped = estop.asserted();
    const bool faultNow = faultSeen || digitalRead(FAULT1) == LOW || digitalRead(FAULT2) == LOW;
    static bool fault = false; // shown until the next f or r
    fault |= faultNow;
    const bool held = stopped || faultNow;
    if (held)
        stop();
    statusLed.set(bsc::StatusLed::stateFor(stopped, fault));

    static unsigned long lastPrint = 0, lastRx = 0;
    static bool wasHeld = true; // so that nothing sent before the start counts
    static bool flood = false;
    int n = Serial.available();
    // A full buffer may have lost an x.
    if (n >= SERIAL_RX_BUFFER_SIZE - 1)
    {
        stop();
        flood = true;
    }
    if (n)
        lastRx = now;
    else if (now - lastRx >= RX_IDLE_MS)
        flood = false;
    // What came before the end of a stop, a fault or a flood does not count, whether it has
    // been read or not. No motor is driven by then, so no x is missed.
    if (held || wasHeld || flood)
    {
        while (n--)
            Serial.read();
    }
    else if (n)
    {
        const char c = Serial.read(); // one a pass
        if (c != '\r' && c != '\n')
        {
            command(c, fault);
            lastPrint = now - PRINT_MS;
        }
    }
    wasHeld = held;
    ramp();

    if (line.sent == line.len && now - lastPrint >= PRINT_MS)
    {
        lastPrint = now;
        formatState(stopped, fault);
    }
    for (int room = Serial.availableForWrite(); room > 0 && line.sent < line.len; room--)
        Serial.write(line.text[line.sent++]);
}
