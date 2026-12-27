// OFF brakes both motors at once, in every mode, as an e-stop press does, and it
// counts at the end of any line. What is not a whole line runs nothing: one that is
// cut, too long or has a zero byte, and what is left after a full receive buffer.
#include "host.h"
#include "globals.h"
#include <DCMotorServo.h>
#include <LMD18200.h>
#include <string>

void setup();
void loop();
extern LMD18200 motor1Driver;
extern LMD18200 motor2Driver;

static bool said(const char *s) { return Serial.out.find(s) != std::string::npos; }
static void passes(int n)
{
    while (n--)
        loop();
}
// In pieces, so that a long line does not fill the receive buffer.
static void type(const std::string &s)
{
    for (size_t i = 0; i < s.size(); i += 20)
    {
        Serial.in += s.substr(i, 20);
        do
            loop();
        while (!Serial.in.empty());
    }
    passes(2);
}
static void wait(unsigned long ms)
{
    host_now += ms;
    passes(2);
}

static const char *const NAMES[3] = {"OPEN", "POS", "SPEED"};
static bool can(int mode, int motor) { return dcmt_mode_refuse_reason(mode, motor) == 0; }
static bool driven(const LMD18200 &m) { return !m.braked && m.lastWrite != 0; }
static bool bothDriven() { return driven(motor1Driver) && driven(motor2Driver); }
// Drives both motors, each in its mode.
static void drive(int mode1 = 0, int mode2 = 0)
{
    host_servo_output[0] = 70;
    host_servo_output[1] = -70;
    type("\n"); // ends what the last case left
    type("BRAKE1=0\nBRAKE2=0\n");
    type(std::string("MODE=") + NAMES[mode1] + "," + NAMES[mode2] + "\n");
    type(mode1 == 0 ? "M1PWM=100\n" : mode1 == 1 ? "M1POS=5000\n" : "M1SPEED=60\n");
    type(mode2 == 0 ? "M2PWM=-100\n" : mode2 == 1 ? "M2POS=-5000\n" : "M2SPEED=-60\n");
    if (!bothDriven())
        host_check("both motors are driven first", false);
    Serial.out.clear();
}
// The state an e-stop press leaves.
static bool isOff()
{
    return motor1Driver.braked && motor2Driver.braked && motor1AppliedPWM == 0 && motor2AppliedPWM == 0 &&
           slice.motor1Brake && slice.motor2Brake && slice.motor1PWM == 0 && slice.motor2PWM == 0 &&
           slice.motor1SpeedSetpoint == 0 && slice.motor2SpeedSetpoint == 0 &&
           slice.motor1PositionSetpoint == host_servo_actual[0] && slice.motor2PositionSetpoint == host_servo_actual[1];
}
static bool staysOff()
{
    const unsigned w1 = motor1Driver.writes, w2 = motor2Driver.writes;
    for (int i = 0; i < 200; i++)
    {
        host_now += 10;
        loop();
        if (!isOff())
            return false;
    }
    return motor1Driver.writes == w1 && motor2Driver.writes == w2;
}

static void everyMode()
{
    for (int m1 = 0; m1 < 3; m1++)
        for (int m2 = 0; m2 < 3; m2++)
        {
            if (!can(m1, 1) || !can(m2, 2))
                continue;
            drive(m1, m2);
            host_servo_actual[0] = 1234;
            host_servo_actual[1] = -40000;
            Serial.in = "OFF\n";
            loop(); // no pass more than this one
            const std::string what = std::string("OFF in ") + NAMES[m1] + "," + NAMES[m2];
            host_check((what + ": both motors braked in the same pass").c_str(), isOff());
            host_check((what + ": the reply").c_str(), Serial.out == "Both motors off\n");
            host_check((what + ": the modes stay").c_str(), slice.mode1 == m1 && slice.mode2 == m2);
            host_servo_actual[0] = 1300; // it coasts, and the brake release holds it there
            host_check((what + ": and nothing resumes").c_str(), staysOff());
            type("BRAKE1=0\nBRAKE2=0\n");
            host_check((what + ": a brake release asks for nothing new").c_str(),
                       slice.motor1PWM == 0 && slice.motor2PWM == 0 && slice.motor1SpeedSetpoint == 0 &&
                           slice.motor2SpeedSetpoint == 0 && slice.motor1PositionSetpoint == 1300);
        }
    drive();
    type("OFF\n");
    host_check("it is no fault, trip or stop", motorFaults == 0 && !commandWatchdog.tripped() && !estopInput.asserted());
    // Driven over I2C counts too, and a newer I2C command counts after it.
    drive();
    const uint8_t release[2] = {0, 0}, pwm[4] = {80, 0, 80, 0};
    type("OF");
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, pwm, 4);
    loop();
    type("F\n");
    host_check("OFF after an I2C command", isOff());
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_BRAKE, release, 2);
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, pwm, 4);
    passes(2);
    host_check("an I2C command after OFF drives again", bothDriven());
}

static void anyLine()
{
    const std::string x40(40, 'x');
    for (const std::string &line : {std::string("OFF"), std::string("off"), std::string(" oFf \t\r"), std::string("M1PWM=5OFF"), std::string("M1PWOFF"),
                                    std::string("OOFF"), std::string("OFOFF"), std::string("OFFOFF"), std::string("OFF;OFF"), std::string("BRAKE1=0OFF"),
                                    std::string("MODE=OFF"), std::string("x\0OFF", 5), std::string("OFF\0", 4), std::string("OFF \0 ", 6), x40 + x40 + "OFF",
                                    x40 + x40 + "OFF" + std::string(50, ' ')})
        for (int how = 0; how < 2; how++)
        {
            drive();
            type(line);
            host_check("an OFF waits for its line end", bothDriven());
            if (how)
                wait(5000);
            else
                type("\n");
            host_check(("an OFF at the end of: " + line).c_str(), isOff() && said("Both motors off") && !said("ERR"));
        }
    for (int n = 0; n < 140; n++)
    {
        drive();
        type(std::string(n, '7') + "OFF\n");
        if (!isOff())
            host_check("an OFF behind a line of any length", false);
    }
    for (const char *line : {"OF", "FF", "O FF", "OFF1", "OFF 1", "OFF;", "OFF M1PWM=5", "OFFS", "0FF", "OF\tF", "M1PWM=0;", "xBRAKE1=1"})
    {
        drive();
        type(std::string(line) + "\n");
        host_check((std::string("no OFF: ") + line).c_str(), bothDriven() && !said("Both motors off"));
    }
    // The line behind an OFF starts from nothing.
    drive();
    type("OFF\nREAD\n\n");
    host_check("the next line is its own", said("B1:1") && Serial.out.find("Both motors off", 5) == std::string::npos);
    slice.motor1Brake = false;
    type("OFF\n");
    slice.motor1Brake = false;
    slice.motor1PWM = 40;
    type("\n");
    host_check("a blank line behind it is none", slice.motor1PWM == 40);
}

static void notWhole()
{
    // Too long, or a zero byte: refused, and nothing of it runs.
    for (const std::string &line : {"M1PWM=" + std::string(60, '0') + "7", "M1PWM=" + std::string(120, '0') + "7", "READ" + std::string(80, ' '),
                                    std::string("M1PWM=7\0", 8), std::string("M1PWM=7\0" "7", 9), std::string("\0M1PWM=7", 8), std::string("\0", 1)})
    {
        drive();
        type(line + "\n");
        host_check("a line too long or with a zero byte is refused",
                   slice.motor1PWM == 100 && Serial.out == "ERR: line too long\n");
        type("M1PWM=50\n");
        host_check("the line behind it counts", slice.motor1PWM == 50);
    }
    drive();
    type("M1PWM=" + std::string(56, '0') + "7\n");
    host_check("63 characters fit", slice.motor1PWM == 7);

    // Half a line, its rest, or just a line end later. Every command, cut anywhere.
    for (const char *whole : {"M1PWM=60", "M2PWM=-255", "BRAKE1=0", "BRAKE2=0", "MODE=OPEN", "MODE=POS", "MODE=SPEED,SPEED", "M1POS=70000", "M1SPEED=100",
                              "WDCLEAR", "FAULTCLEAR", "WDOG=100", "PIDPOS=1,2,3", "PIDSPEED=1,2,3", "SPEEDFF=1,2,3,4,5,6"})
        for (size_t n = 1; n <= strlen(whole); n++)
        {
            type("OFF\n");
            Serial.out.clear();
            type(std::string(whole, n));
            wait(4900);
            const bool early = !Serial.out.empty();
            wait(100);
            const bool cut = Serial.out == "ERR: line cut, send it again\n";
            type(std::string(whole + n) + "\n");
            wait(3600000);
            if (early || !cut || !isOff() || commandWatchdog.timeoutMs() != 0 || slice.mode1 != OPEN_LOOP)
                host_check((std::string("a cut line runs nothing: ") + whole).c_str(), false);
        }
    host_check("no cut line ran", isOff());
    drive();
    for (const char *k : {"M", "1", "P", "W", "M", "=", "6", "\n"})
    {
        type(k);
        host_now += 4900;
    }
    passes(2);
    host_check("a line typed slowly counts", slice.motor1PWM == 6 && !said("ERR"));
    type("M1PWM=61");
    host_now += 5000;
    Serial.in += "\n";
    passes(2);
    host_check("a byte that waits is not late", slice.motor1PWM == 61);
    wait(60000);
    host_check("no line, no message", !said("ERR"));
    // A line end that comes between two questions to the port, after 5 s.
    static int asked, nth;
    for (nth = 1; nth <= 4; nth++)
    {
        drive();
        type("M1PWM=9");
        host_now += 5000;
        asked = 0;
        Serial.onAvailable = [] {
            if (++asked == nth)
                Serial.in += "\n";
        };
        passes(6);
        Serial.onAvailable = nullptr;
        host_check("a late line end runs nothing", slice.motor1PWM == 100 && said("ERR: line cut"));
    }
    // A byte that comes between the question and the reading waits for the next pass, or
    // the 5 s would run from the one before it.
    drive();
    type("M1PWM=");
    host_now += 4980;
    asked = 0;
    nth = 1;
    Serial.onAvailable = [] {
        if (++asked == nth)
            Serial.in += "7";
    };
    loop();
    Serial.onAvailable = nullptr;
    passes(40);
    type("\n");
    host_check("a byte just in time starts the 5 s again", slice.motor1PWM == 7);
    // A zero byte alone is dropped too.
    type(std::string("\0", 1));
    wait(5000);
    type("M1PWM=8\n");
    host_check("a cut zero byte leaves nothing", slice.motor1PWM == 8);
    // Two halves that join up inside the 5 s are one line, and refused.
    drive();
    type("M1PWM=2");
    type("M1PWM=20\n");
    host_check("two halves are no command", slice.motor1PWM == 100 && said("Ignored: expected"));
}

static void overrun()
{
    drive();
    Serial.in = std::string(61, 'x') + "\n";
    passes(2);
    host_check("62 bytes at once are no overrun", bothDriven() && !said("OVERRUN"));
    for (int mode = 0; mode < 3; mode++)
    {
        if (!can(mode, 1) || !can(mode, 2))
            continue;
        drive(mode, mode);
        // The end of a line that joins up, and whole lines behind it.
        Serial.in = std::string(45, 'x') + "\nM1PWM=255\nBRAKE1=0\n";
        loop();
        host_check("a full receive buffer brakes both motors", isOff() && said("ERR: OVERRUN, motors off"));
        host_check("and nothing left in it runs", staysOff() && Serial.in.empty());
    }
    drive();
    const uint8_t release[2] = {0, 0}, pwm[4] = {80, 0, 80, 0};
    Serial.in = std::string(63, 'x');
    loop();
    for (int i = 0; i < 20; i++) // no pause of 100 ms
    {
        host_now += 90;
        loop();
        Serial.in += "BRAKE1=0\nM1PWM=20\nx";
        loop();
    }
    host_check("input is dropped until the line is idle", isOff());
    wait(100);
    host_check("what is left at the end goes without a word", !said("cut"));
    type("READ\n");
    host_check("then lines count", said("Mode:"));
    Serial.in = std::string(63, 'x');
    loop();
    // I2C drives again meanwhile: only OFF counts, or a buffer that fills up again.
    for (int again = 0; again < 3; again++)
    {
        host_send(DCMT_TYPE_ID, DCMT_OP_SET_BRAKE, release, 2);
        host_send(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, pwm, 4);
        Serial.in += "M1PWM=20\n";
        passes(2);
        host_check("I2C counts all along", bothDriven() && slice.motor1PWM == 80);
        Serial.out.clear();
        Serial.in += again == 0 ? std::string("xxOFF\n") : again == 1 ? std::string(63, 'x') : std::string("OFF");
        loop();
        if (again == 2)
            wait(100); // without its line end
        host_check("OFF, or a second overrun, brakes both", isOff() && !said("OVERRUN"));
    }
    wait(200);
    type("BRAKE1=0\nM1PWM=20\n");
    host_check("after 100 ms of silence lines count again", slice.motor1PWM == 20 && driven(motor1Driver));
    // What was in hand before it is gone.
    drive();
    type("M1PWM=");
    Serial.in = std::string(63, 'x');
    loop();
    wait(200);
    type("5\n");
    host_check("half a line before an overrun is gone", isOff());
    drive();
    type(std::string(70, 'x'));
    Serial.in = std::string(63, 'x');
    loop();
    wait(200);
    type("BRAKE1=0\nM1PWM=30\n");
    host_check("so is one that was too long", slice.motor1PWM == 30);
}

// The two motors share their code: each command reaches its own.
static void eachMotor()
{
    for (int m = 0; m < 2; m++)
    {
        const std::string M = m ? "M2" : "M1";
        const int16_t &pwm = m ? slice.motor2PWM : slice.motor1PWM, &other = m ? slice.motor1PWM : slice.motor2PWM;
        drive();
        type(M + "PWM=33\n");
        host_check("its PWM", pwm == 33 && (other == 100 || other == -100) && Serial.out == M + "PWM-> 33\n");
        if (!can(1, 1 + m))
            continue;
        type(m ? "MODE=OPEN,POS\n" : "MODE=POS,OPEN\n");
        Serial.out.clear();
        type(M + "PWM=44\n");
        host_check("no PWM in a closed mode", pwm == 0 && Serial.out == M + "PWM only valid with motor " + std::to_string(m + 1) + " in OPEN mode\n");
        type("OFF\n");
        type(M + "POS=777\n");
        passes(5);
        host_check("a setpoint after OFF stands", (m ? slice.motor2PositionSetpoint : slice.motor1PositionSetpoint) == 777);
        type("OFF\n");
        passes(5);
        host_check("and another OFF ends it", isOff());
    }
}

int main()
{
    setup();
    loop();
    eachMotor();
    everyMode();
    anyLine();
    notWhole();
    overrun();
    return host_finish();
}
