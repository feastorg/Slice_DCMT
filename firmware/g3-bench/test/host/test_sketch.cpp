// The bench sketch against a model of the board: two drivers with PWM, direction and BRAKE,
// the stop that gates the PWM, and Timer1 with its delay. A test can put a stop or a fault at
// every single step.
#include <Arduino.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "../../src/main.cpp"

static const int D2 = 2;
// By motor: PWM, direction, BRAKE, fault, as on the board.
static const int PWM[2] = {10, 9}, DIR[2] = {11, 7}, BRAKE[2] = {12, 8}, THRM[2] = {13, 6};
static const int COM[2] = {0x20, 0x80};

// ---- Timer1: its output is right only two periods, 4.1 ms, after it was connected.
static unsigned long connectedAt[2];
static bool connected(int m) { return TCCR1A & COM[m]; }
static int counts(int m) { return m ? OCR1A : OCR1B; }

static bool sawGlitch, sawWrongTimer, sawDrive, sawBoth, sawDown, sawFlip;
static double lastDrive[2], biggestStep;
static int lastDir[2];

// ---- What a motor gets: -1 to 1 times the supply. BRAKE HIGH is off.
static bool gate(int m) { return hostLevel[D2] == HIGH && hostLevel[BRAKE[m]] == LOW; }
static double drive(int m)
{
    if (!gate(m))
        return 0;
    const double duty = connected(m) ? counts(m) / 255.0 : hostLevel[PWM[m]];
    return hostLevel[DIR[m]] ? -duty : duty;
}
static bool pwmLow() { return !connected(0) && !connected(1) && !hostLevel[PWM[0]] && !hostLevel[PWM[1]]; }
static void look()
{
    if (TCCR1A & ~0xA1 || (hostWdtOn && (!(TCCR1A & 1) || TCCR1B != 3)))
        sawWrongTimer = true;
    for (int m = 0; m < 2; m++)
    {
        if (connected(m) && hostMs < connectedAt[m] + 5 && gate(m))
            sawGlitch = true;
        const double now = drive(m);
        sawDrive |= now != 0;
        sawFlip |= now != 0 && hostLevel[DIR[m]] != lastDir[m] && lastDrive[m] != 0;
        sawDown |= now != 0 && fabs(now) < fabs(lastDrive[m]);
        if (fabs(now) > fabs(lastDrive[m]) && fabs(now) - fabs(lastDrive[m]) > biggestStep)
            biggestStep = fabs(now) - fabs(lastDrive[m]);
        lastDrive[m] = now;
        lastDir[m] = hostLevel[DIR[m]];
    }
    sawBoth |= drive(0) != 0 && drive(1) != 0;
}

// ---- A stop or a fault at step `at`, gone again at once, or staying; or the end of a fault.
// A Fault is over before the interrupt runs, whether it is held up or not.
static int at = 0;
static enum { None, Stop, StopStays, Fault, FaultStays, FaultEnds } what = None;
static int who = 0; // the motor whose fault it is
static bool inHook = false;
static int heldUp = 0; // faults that came with the interrupts off
static void faultIsr() { who ? PCINT2_vect() : PCINT0_vect(); }
static void hit()
{
    if (what == Stop || what == StopStays)
    {
        hostLevel[D2] = LOW;
        look();
        hostEdge(); // the falling edge
        if (what == Stop)
        {
            hostLevel[D2] = HIGH;
            look();
            hostEdge();
        }
    }
    else
    {
        hostLevel[THRM[who]] = what == FaultStays ? LOW : HIGH;
        heldUp += what == Fault && hostMasked;
        if (hostMasked)
            hostFaultPending = true;
        else
            faultIsr();
    }
}
static void step()
{
    if (inHook || !at || --at)
        return;
    inHook = true;
    hit();
    inHook = false;
}
static void onRegister()
{
    static int before = 0;
    for (int m = 0; m < 2; m++)
        if (connected(m) && !(before & COM[m]))
            connectedAt[m] = hostMs;
    before = TCCR1A;
    look();
    step();
}
static void onPin(uint8_t, int, int)
{
    look();
    step();
}
static void onDelay()
{
    look();
    step();
}

static void run(int ms)
{
    while (ms--)
    {
        hostMs++;
        loop();
        look();
    }
}
static void send(const char *s)
{
    Serial.in += s;
    run((int)strlen(s));
}
static bool printed(const char *s) { return Serial.out.find(s) != std::string::npos; }
static bool quiet(int ms) // off, and it stays off
{
    bool low = true;
    sawDrive = false;
    while (ms--)
    {
        run(1);
        low &= pwmLow();
    }
    return low && !sawDrive;
}
static bool ledIs(int r, int g, int b) { return bsc_host_led_frame[1] == r && bsc_host_led_frame[0] == g && bsc_host_led_frame[2] == b; }
static bool ledGreen() { return ledIs(0, 25, 0); }
static bool ledRed() { return ledIs(50, 0, 0); }
static bool ledAmber() { return ledIs(50, 16, 0); }
static void press() { hostLevel[D2] = LOW; hostEdge(); }
static void release() { hostLevel[D2] = HIGH; hostEdge(); }
static void faultOn() { hostLevel[THRM[who]] = LOW; faultIsr(); }
static void faultOff() { hostLevel[THRM[who]] = HIGH; faultIsr(); }
static bool near(double a, double b) { return fabs(a - b) < 1e-9; }
static bool brakes(int m) { return pwmLow() && hostLevel[BRAKE[m]] == LOW; }
static void clearState(int m)
{
    at = 0;
    hostLevel[D2] = hostLevel[THRM[0]] = hostLevel[THRM[1]] = HIGH;
    run(200);
    send("x");
    send(m ? "2" : "1");
}
static const char *const ways[2] = {"f", "r"};
static double sign(const char *way) { return *way == 'f' ? 1 : -1; }
static void go(int m, const char *way, const char *to, int ms) // from off
{
    send(way);
    CHECK(connected(m) && !connected(!m) && drive(m) == 0 && !hostLevel[BRAKE[m]]);
    CHECK(hostLevel[DIR[m]] == (*way == 'r'));
    run(2000);
    send(to);
    run(ms);
}

// Whether the sketch still runs a second after this was typed.
static bool hangs(const char *typed)
{
    fflush(stdout);
    const pid_t child = fork();
    if (!child)
    {
        alarm(1);
        send(typed);
        run(100);
        _exit(0);
    }
    int status;
    waitpid(child, &status, 0);
    return WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM;
}

int main()
{
    hostOnPin = onPin;
    hostOnRegister = onRegister;
    hostOnDelay = onDelay;
    hostOnFault = faultIsr;

    // The start: PWM LOW and BRAKE HIGH before they are outputs, inputs as they should be.
    for (int pin : {D2, 13, 6, 9, 10, 7, 11})
        hostLevel[pin] = HIGH; // the pins float, and the boot loader has left D13 an output
    hostMode[13] = OUTPUT;
    Serial.in = "1fh";
    static bool blue = true, order = true;
    static int reads = 0;
    hostOnRead = [] {
        reads++;
        blue &= ledIs(0, 0, 50);
    };
    hostOnPin = [](uint8_t pin, int level, int mode) {
        for (int m = 0; m < 2; m++)
            order &= !(mode == OUTPUT && ((pin == PWM[m] && level) || (pin == BRAKE[m] && !level)));
    };
    hostMsStep = 1;
    setup();
    hostMsStep = 0;
    hostOnRead = step;
    hostBeforeWrite = step;
    hostOnPin = onPin;
    CHECK(order && blue && reads > 100 && hostMs >= 1000);
    for (int m = 0; m < 2; m++)
    {
        CHECK(hostMode[PWM[m]] == OUTPUT && hostMode[DIR[m]] == OUTPUT && hostMode[BRAKE[m]] == OUTPUT);
        CHECK(hostMode[THRM[m]] == INPUT);
        CHECK(!hostLevel[PWM[m]] && hostLevel[BRAKE[m]]);
        hostLevel[THRM[m]] = HIGH;
    }
    CHECK(hostMode[D2] == INPUT);
    for (int pin : {A0, A1, A2, A3})
        CHECK(hostMode[pin] == INPUT_PULLUP);
    CHECK(hostIsrPin == D2 && hostIsrMode == CHANGE);
    CHECK(PCMSK0 == 1 << 5 && PCMSK2 == 1 << 6 && PCICR == 5); // PB5 and PD6
    CHECK(hostWdtWentOff && hostWdtOn && hostWdtTimeout == WDTO_250MS);
    CHECK(quiet(3000) && ledGreen()); // what was sent before the start does not count
    CHECK(hostLevel[8] && hostLevel[12] && hostWdtResets == 3000);

    // The line, once a second. Each encoder input and current sense by its own name.
    run(1000);
    Serial.out.clear();
    run(3000);
    const char *const idle = "D2=1 A0=0 A1=0 A2=0 A3=0 A6=0 A7=0 D6=1 D13=1 D10=0% D11=0 D12=1 MOT1=off\r\n";
    CHECK(Serial.out == std::string(idle) + idle + idle);
    Serial.out.clear();
    run(20000);
    int lines = 0;
    for (char c : Serial.out)
        lines += c == '\n';
    CHECK(lines == 20);
    hostLevel[A0] = hostLevel[A2] = hostLevel[A3] = HIGH;
    hostAnalog[A6] = 612;
    hostAnalog[A7] = 1023;
    Serial.out.clear();
    run(1100);
    CHECK(printed("A0=1 A1=0 A2=1 A3=1 A6=612 A7=1023 D6=1 "));
    hostLevel[A0] = LOW;
    hostLevel[A1] = HIGH;
    Serial.out.clear();
    run(1100);
    CHECK(printed("A0=0 A1=1 A2=1 A3=1 "));
    hostLevel[A0] = HIGH;

    // Nothing without f or r, and x leaves an idle motor off.
    send("qh2qhx0");
    CHECK(quiet(3000) && hostLevel[8] && hostLevel[12]);
    send("1");

    // The figures of steps 11 to 14, on both motors, both ways.
    for (int m = 0; m < 2; m++)
        for (const char *way : ways)
        {
            const double s = sign(way);
            clearState(m);
            biggestStep = 0;
            sawDown = false;
            send(way);
            CHECK(connected(m) && drive(m) == 0 && !hostLevel[BRAKE[m]]);
            Serial.out.clear();
            run(100);
            CHECK(printed(m ? "MOT2=wait\r\n" : "MOT1=wait\r\n"));
            sawDrive = false;
            for (int ms = 0; ms < 1800; ms += 100) // not before two seconds
            {
                send("qh");
                run(98);
            }
            CHECK(!sawDrive);
            run(200);
            Serial.out.clear();
            run(1000);
            CHECK(!sawDrive);
            CHECK(printed(s > 0 ? "=+0%\r\n" : "=-0%\r\n"));
            send("q");
            run(1200);
            CHECK(drive(m) * s > 0.22 && drive(m) * s < 0.25);
            run(100);
            CHECK(near(drive(m) * s, 64 / 255.0));
            CHECK(drive(!m) == 0 && hostLevel[BRAKE[!m]] == (m == 0 ? hostLevel[8] : hostLevel[12]));
            Serial.out.clear();
            run(1000);
            if (m == 0)
                CHECK(printed(s > 0 ? " D10=25% D11=0 D12=0 MOT1=+25%\r\n" : " D10=25% D11=1 D12=0 MOT1=-25%\r\n"));
            else
                CHECK(printed(s > 0 ? " D9=25% D7=0 D8=0 MOT2=+25%\r\n" : " D9=25% D7=1 D8=0 MOT2=-25%\r\n"));
            send("h");
            run(1100);
            CHECK(drive(m) * s > 0.45 && drive(m) * s < 0.5);
            run(200);
            CHECK(near(drive(m) * s, 128 / 255.0));
            Serial.out.clear();
            run(1000);
            CHECK(printed(s > 0 ? "=+50%\r\n" : "=-50%\r\n"));
            // While it is driven nothing but x and 0 does anything.
            send("qfr12qfrh");
            run(1000);
            CHECK(near(drive(m) * s, 128 / 255.0));
            CHECK(!sawDown && biggestStep <= 1 / 255.0 + 1e-9);
            // x: PWM 0 and BRAKE LOW, at once, and it stays so.
            Serial.in = m ? "0" : "x";
            run(1);
            CHECK(brakes(m));
            Serial.out.clear();
            run(1000);
            CHECK(printed("=brake\r\n"));
            send("qh");
            CHECK(quiet(3000) && brakes(m));
        }
    // q while it is still on its way up to h: it goes on to h.
    clearState(0);
    go(0, "f", "h", 300);
    send("q");
    run(3000);
    CHECK(near(drive(0), 128 / 255.0));
    send("x");
    // x behind what is unread, and without line ends or with.
    go(0, "r", "", 0);
    Serial.in = "h\r\nqx";
    run(5);
    CHECK(brakes(0) && quiet(1000));
    // The other way straight after x: the wait starts again.
    go(0, "f", "h", 3000);
    send("xr");
    CHECK(hostLevel[11] && drive(0) == 0);
    sawDrive = false;
    run(1900);
    send("h");
    CHECK(!sawDrive);
    // Other motor straight after x: the first one stays braked.
    clearState(0);
    go(0, "f", "h", 3000);
    send("x2f");
    CHECK(!hostLevel[12] && !hostLevel[8] && !connected(0) && connected(1));
    run(2000);
    send("q");
    run(1400);
    CHECK(near(drive(1), 64 / 255.0) && drive(0) == 0 && !hostLevel[12]);
    clearState(0);
    // The other motor's key while this one waits: this one is not on any more.
    send("f2");
    run(2100);
    send("qh");
    CHECK(quiet(1000));
    send("1");
    // Other characters do nothing.
    clearState(0);
    send("3FRQHX 9AbN");
    CHECK(quiet(1000));

    // A stop and a fault of either motor at every stage: the wait, the ramp, the full duty. The
    // interrupt alone, before any pass. The motor then brakes.
    int stages = 0;
    for (int m = 0; m < 2; m++)
        for (const char *way : ways)
            for (int kind = 0; kind < 6; kind++)
                for (int ms = 0; ms < 5000; ms += 310)
                {
                    clearState(m);
                    send(way);
                    if (ms < 2000)
                        run(ms);
                    else
                    {
                        run(2000);
                        send("h");
                        run(ms - 2000);
                    }
                    what = kind == 0 ? Stop : kind == 1 ? StopStays : kind % 2 ? FaultStays : Fault;
                    who = kind >= 4;
                    hit();
                    CHECK(brakes(m));
                    run(1);
                    CHECK(kind < 2 ? ledRed() : ledAmber());
                    run(100);
                    if (what == StopStays)
                        release();
                    if (what == FaultStays)
                        faultOff();
                    CHECK(quiet(2500) && brakes(m));
                    CHECK(kind < 2 ? ledGreen() : ledAmber());
                    send("qh");
                    CHECK(quiet(100));
                    send(way); // and a new command works, from 0 %
                    run(1);
                    CHECK(connected(m) && drive(m) == 0 && ledGreen());
                    stages++;
                }

    // The same at every single step of the passes that take a command and that ramp.
    int places = 0;
    for (int m = 0; m < 2; m++)
        for (const char *way : ways)
            for (int kind = 0; kind < 6; kind++)
                for (int from = 0; from < 4; from++) // f or r after x; over the other one; h; a ramp
                    for (int n = 1;; n++)
                    {
                        clearState(m);
                        if (from == 1)
                            send(*way == 'f' ? "r" : "f");
                        if (from >= 2)
                            go(m, way, from == 3 ? "h" : "", from == 3 ? 1000 : 0);
                        what = kind == 0 ? Stop : kind == 1 ? StopStays : kind % 2 ? FaultStays : Fault;
                        who = kind >= 4;
                        at = n;
                        Serial.in = from == 3 ? "" : from == 2 ? "h" : way;
                        for (int i = 0; at && i < (from >= 2 ? 21 : 1); i++)
                            run(1);
                        if (at) // past the last step
                        {
                            at = 0;
                            break;
                        }
                        CHECK(pwmLow()); // at the end of the same pass
                        run(1);
                        CHECK(brakes(m));
                        run(100);
                        hostLevel[D2] = hostLevel[THRM[0]] = hostLevel[THRM[1]] = HIGH;
                        hostEdge();
                        CHECK(quiet(200));
                        places++;
                    }
    CHECK(places > 300 && heldUp > 0);

    // A fault that ends at any single step while an f waits: it stays off, and the next f counts.
    int ends = 0;
    for (who = 0; who < 2; who++)
        for (int n = 1;; n++)
        {
            clearState(0);
            faultOn();
            run(100);
            what = FaultEnds;
            at = n;
            Serial.in = "f";
            run(1);
            if (at) // past the last step
                break;
            CHECK(pwmLow());
            Serial.in += "f"; // sent before the first pass after the end
            run(1);
            CHECK(quiet(100) && ledAmber());
            send("f");
            run(1);
            CHECK(connected(0) && ledGreen());
            ends++;
        }
    CHECK(ends > 5);

    // What was sent before a stop or a fault was over, read or unread, does not count.
    for (int hold = 0; hold < 3; hold++)
        for (const char *old : {"f", "r", "2f", "xr"})
            for (int unread = 0; unread < 2; unread++)
            {
                clearState(0);
                who = hold == 2;
                hold ? faultOn() : press();
                run(100);
                if (!unread)
                    send(old);
                hold ? faultOff() : release();
                do // the last of these passes is the first after the end
                {
                    if (unread)
                        Serial.in = old;
                    run(1);
                } while (estop.asserted());
                CHECK(Serial.in.empty() && quiet(300));
                send("f");
                CHECK(connected(0));
            }

    // The lines and colours with a stop, a fault, and both. A level without an edge too.
    for (int m = 0; m < 2; m++)
    {
        clearState(0);
        go(0, "f", "h", 3000);
        hostLevel[THRM[m]] = LOW;
        run(1);
        CHECK(ledAmber() && brakes(0));
        Serial.out.clear();
        run(1100);
        CHECK(printed(m ? " D6=0 D13=1 " : " D6=1 D13=0 ") && printed("MOT1=brake FAULT\r\n"));
        send("frh");
        CHECK(quiet(2500)); // refused
        press();
        Serial.out.clear();
        run(1100);
        CHECK(ledRed() && printed("D2=0 ") && printed("MOT1=brake STOP FAULT\r\n"));
    }
    clearState(0);
    go(0, "f", "h", 3000);
    hostLevel[D2] = LOW;
    run(1);
    CHECK(ledRed() && brakes(0));

    // A full receive buffer: PWM 0, and nothing until it has been quiet for 100 ms.
    clearState(0);
    go(0, "f", "h", 3000);
    Serial.in = std::string(62, 'b');
    run(1);
    CHECK(near(drive(0), 128 / 255.0));
    Serial.in = std::string(61, 'b') + "fh";
    run(1);
    CHECK(brakes(0) && Serial.in.empty());
    for (int i = 0; i < 10; i++)
    {
        Serial.in = "f";
        run(99);
    }
    CHECK(pwmLow());
    run(2);
    send("f");
    CHECK(connected(0));

    // Printing never waits, nor holds anything up, and no line is cut short.
    clearState(0);
    go(0, "f", "h", 3000);
    run(100);
    Serial.out.clear();
    Serial.room = 5;
    while (Serial.out.empty())
        run(1);
    Serial.room = 0;
    run(3000);
    CHECK(Serial.out == "D2=1 " && near(drive(0), 128 / 255.0));
    press();
    CHECK(brakes(0));
    release();
    Serial.room = 63;
    run(2500);
    CHECK(Serial.out.find("D2=", 1) == Serial.out.find('\n') + 1);

    // HANG, and nothing near it. The PWM goes on until the watchdog's reset.
    clearState(0);
    CHECK(hangs("HANG") && hangs("HHANG") && hangs("HA\r\nNG") && hangs("fHANG"));
    CHECK(!hangs("hang") && !hangs("HAN") && !hangs("HAANG") && !hangs("H A N G") && !hangs("ANGH"));
    press();
    CHECK(!hangs("HANG")); // not in a stop

    CHECK(!sawGlitch);     // no driver on before its Timer1 output is right
    CHECK(!sawWrongTimer); // 490 Hz, not inverted
    CHECK(!sawDown);       // never to a lower duty but 0
    CHECK(!sawFlip);       // never the other way under power
    CHECK(!sawBoth);
    printf("%d stages, %d single steps, %d ends of a fault\n", stages, places, ends);
    return checkReport("test_sketch");
}
