// A line begun before a hold (an e-stop, a watchdog trip, a stall fault) began or ended
// does not run after it: half a BRAKE1= and a 0 after the release would let a brake go.
// Only OFF counts, however old it is.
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
static void type(const std::string &s)
{
    Serial.in += s;
    do
        loop();
    while (!Serial.in.empty());
    passes(2);
}
static const uint8_t RELEASE[2] = {0, 0}, PWM[4] = {80, 0, 80, 0};
static void drive()
{
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_BRAKE, RELEASE, 2);
    host_send(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, PWM, 4);
    passes(2);
}
static bool braked() { return motor1Driver.braked && motor2Driver.braked && slice.motor1Brake && slice.motor2Brake; }

enum { Estop, Trip, Fault, Holds };
enum { BySerial, ByI2c };
static void arm(uint16_t ms)
{
    const uint8_t d[2] = {(uint8_t)ms, (uint8_t)(ms >> 8)};
    host_send(DCMT_TYPE_ID, BREAD_OP_SET_WATCHDOG, d, 2);
}
static bool held() { return estopInput.asserted() || commandWatchdog.tripped() || motorFaults; }
static void begin(int hold)
{
    if (hold == Estop)
        host_estop_level = LOW;
    if (hold == Trip)
    {
        arm(100);
        host_now += 100;
    }
    if (hold == Fault)
        host_servo_stalled[0] = true;
    passes(2);
    host_check("the hold is on", held() && braked());
}
// The release, or an I2C clear.
static void end(int hold)
{
    if (hold == Estop)
        host_estop_level = HIGH;
    if (hold == Trip)
    {
        arm(0);
        host_send(DCMT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP, nullptr, 0);
    }
    if (hold == Fault)
        host_send(DCMT_TYPE_ID, BREAD_OP_CLEAR_FAULTS, nullptr, 0);
}
static void endSeen(int hold)
{
    end(hold);
    passes(hold == Estop ? 40 : 1);
    host_check("the hold is over", !held());
}

int main()
{
    setup();
    loop();

    for (int hold = 0; hold < Holds; hold++)
    {
        const std::string name = hold == Estop ? "e-stop: " : hold == Trip ? "trip: " : "fault: ";
        // Split at every place: the first part before the hold, or in it, and the rest
        // after it. Each would let a brake go, or clear or set something.
        for (const char *line : {"BRAKE1=0\n", "BRAKE2=0\n", "WDOG=500\n", "BRAKE1=1\n", "READ\n"})
            for (size_t n = 1; n < strlen(line); n++)
                for (int before = 0; before < 2; before++)
                {
                    if (before)
                        type(std::string(line, n));
                    begin(hold);
                    if (!before)
                        type(std::string(line, n));
                    endSeen(hold);
                    Serial.out.clear();
                    type(line + n);
                    if (!braked() || commandWatchdog.timeoutMs() != 0 || Serial.out != "ERR: STALE, send it again\n")
                        host_check((name + "a line begun before its end does not count: " + line).c_str(), false);
                }
        // A whole line that is still unread when the hold ends, and one behind it.
        begin(hold);
        end(hold);
        if (hold == Estop)
            while (estopInput.asserted()) // the last of these passes sees the end
            {
                Serial.in = "BRAKE1=0\nBRAKE2=0\n";
                loop();
            }
        else
            Serial.in = "BRAKE1=0\nBRAKE2=0\n";
        Serial.out.clear();
        passes(4);
        host_check((name + "nor do lines still unread at its end").c_str(), braked() && !said("released"));
        type("BRAKE1=0\n");
        host_check((name + "a new one does").c_str(), !slice.motor1Brake && said("Motor1 brake released"));

        // OFF counts, begun before, in or after it.
        for (size_t n = 1; n < 4; n++)
        {
            begin(hold);
            type(std::string("OFF\n", n));
            endSeen(hold);
            drive();
            host_check((name + "driven again over I2C").c_str(), !motor1Driver.braked && motor1Driver.lastWrite == 80);
            Serial.out.clear();
            type("OFF\n" + n);
            host_check((name + "an old OFF counts").c_str(), braked() && slice.motor1PWM == 0 && Serial.out == "Both motors off\n");
        }
        begin(hold);
        Serial.out.clear();
        type("OFF\n");
        host_check((name + "OFF during it is answered, and does not end it").c_str(), held() && braked() && said("Both motors off"));
        // During it: what could move says why, also when it is old. A setting begun
        // before it is old, one begun in it counts.
        Serial.out.clear();
        type("M1PWM=9\nBRAKE1=0\n");
        host_check((name + "a command during it says why").c_str(), said("Ignored: ") && !said("STALE") && braked());
        endSeen(hold);
        type("M1P");
        begin(hold);
        Serial.out.clear();
        type("WM=9\n");
        host_check((name + "so does one begun before it").c_str(), said("Ignored: ") && !said("STALE"));
        endSeen(hold);
        type("WDO");
        begin(hold);
        Serial.out.clear();
        type("G=500\n");
        host_check((name + "a setting begun before it").c_str(), said("STALE") && commandWatchdog.timeoutMs() != 500);
        type("WDOG=600\n");
        host_check((name + "a setting begun in it").c_str(), commandWatchdog.timeoutMs() == 600);
        arm(0);
        endSeen(hold);
        // A line too long that is old.
        begin(hold);
        type(std::string(40, 'x'));
        type(std::string(40, 'x'));
        endSeen(hold);
        Serial.out.clear();
        type("\n");
        host_check((name + "a line too long and old").c_str(), Serial.out == "ERR: STALE, send it again\n");
    }

    // A clear begun before the trip clears nothing; one begun in it does, and the lines
    // right behind it count.
    for (int hold : {Trip, Fault})
    {
        const char *clear = hold == Trip ? "WDCLEAR\n" : "FAULTCLEAR\n";
        type(std::string(clear, 3));
        begin(hold);
        arm(0);
        Serial.out.clear();
        type(clear + 3);
        host_check("an old clear clears nothing", held() && said("STALE"));
        type(std::string(clear) + "BRAKE1=0\nM1PWM=33\n");
        host_check("the lines behind a serial clear count", !held() && motor1Driver.lastWrite == 33 && !motor1Driver.braked);
    }
    // The watchdog cleared with another hold beginning: only its own bit is taken.
    begin(Trip);
    arm(0);
    Serial.in = "WDCLEAR\nBRAKE1=0\n";
    loop();
    host_estop_level = LOW;
    Serial.out.clear();
    passes(3);
    host_check("a stop behind a clear counts", braked() && !said("released"));
    endSeen(Estop);

    // An old line, or an old OFF, does not feed the watchdog; a new one does.
    for (const char *line : {"READ\n", "OFF\n"})
        for (int old = 0; old < 2; old++)
        {
            begin(Estop);
            if (old)
                type(std::string(line, 2));
            endSeen(Estop);
            arm(1000);
            host_now += 700;
            type(line + (old ? 2 : 0));
            host_now += 700;
            passes(2);
            host_check(old ? "an old line does not feed the watchdog" : "a new one does", commandWatchdog.tripped() == (old == 1));
            arm(0);
            host_send(DCMT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP, nullptr, 0);
            passes(2);
        }

    // Nor does an OFF in input that is dropped.
    Serial.in = std::string(63, 'x');
    loop();
    arm(1000);
    for (int i = 0; i < 12; i++)
    {
        host_now += 90;
        Serial.in += "\nOFF\n";
        passes(2);
    }
    host_check("nor does an OFF in dropped input", said("Both motors off") && commandWatchdog.tripped());
    arm(0);
    host_send(DCMT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP, nullptr, 0);
    host_now += 200;
    passes(3);

    // A trip or a fault that I2C clears before the serial line is looked at.
    for (int h : {Trip, Fault})
    {
        drive();
        type("BRAKE1=");
        if (h == Trip)
        {
            arm(100);
            host_now += 100;
            watchdogLogic();
        }
        else
        {
            host_servo_stalled[0] = true;
            checkMotorFaults();
        }
        host_check("it was on", held());
        end(h);
        Serial.out.clear();
        type("0\n");
        host_check("a hold that is over at once counts", braked() && said("STALE"));
    }

    // An I2C clear between any two steps of a pass that handles a line begun in the hold.
    static int step, at;
    static int hold;
    for (hold = Trip; hold <= Fault; hold++)
        for (at = 1; at < 5; at++)
        {
            begin(hold);
            type("BRAKE1=");
            Serial.in = "0\n";
            step = 0;
            Serial.onAvailable = [] {
                if (++step == at)
                    end(hold);
            };
            passes(4);
            Serial.onAvailable = nullptr;
            host_check("a clear at any moment lets no brake go", braked());
            end(hold);
            passes(2);
        }
    return host_finish();
}
