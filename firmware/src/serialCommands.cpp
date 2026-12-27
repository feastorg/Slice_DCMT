// src/serialCommands.cpp
#include <Arduino.h>
#include <string.h>
#include <stdlib.h>
#include <bread/dcmt_ops.h>
#include "globals.h"

// Static receive buffer — no heap allocation.
static char cmdBuf[64];
static uint8_t cmdIdx = 0;
static bool cmdBad = false;    // the line is too long or has a zero byte
static uint8_t offMatched = 0; // letters of OFF that the line ends in; 3: it is an OFF

static const uint16_t RX_IDLE_MS = 100;
static const uint16_t RX_LINE_MS = 5000; // a line that stops for that long is dropped
static bool rxOverrun = false; // dropping input until the line is idle
static uint8_t rxOld = 0;      // unread bytes from before the last change of a hold
static bool rxStale = false;   // the line in hand has a byte from before it

// The holds (e-stop, watchdog trip, motor fault) as checkStale() last saw them. An
// I2C clear can end one at any time after, or before it was seen.
static uint8_t seenOffs = 0, seenFaults = 0;
static bool seenEstop = false, seenTripped = false;
static bool holdChanged()
{
    return motorsOffCount != seenOffs || estopInput.asserted() != seenEstop ||
           commandWatchdog.tripped() != seenTripped || motorFaults != seenFaults;
}

// OFF is no hold: the lines behind it count.
static void serialOff()
{
    motorsOff();
    seenOffs++;
}

static bool starts_with_P(const char *s, PGM_P prefix)
{
    return strncmp_P(s, prefix, strlen_P(prefix)) == 0;
}

static const char *after_prefix_P(const char *s, PGM_P prefix)
{
    return s + strlen_P(prefix);
}

// What stands behind M1<name> or M2<name>, and which motor (0 or 1); nullptr if
// cmd is neither. Both motors share their code: flash is short on some builds.
static const char *after_motor_P(const char *cmd, PGM_P name, uint8_t &motor)
{
    if (cmd[0] != 'M' || (cmd[1] != '1' && cmd[1] != '2') || !starts_with_P(cmd + 2, name))
        return nullptr;
    motor = cmd[1] - '1';
    return after_prefix_P(cmd + 2, name);
}

// "M1PWM-> 60"
static void printMotor(uint8_t motor, const __FlashStringHelper *name, long v)
{
    Serial.print('M');
    Serial.print(motor + 1);
    Serial.print(name);
    Serial.print(F("-> "));
    Serial.println(v);
}

// Numbers are parsed strictly (#60, bread-infra spec/slice/firmware.md):
// the whole token must parse and be in range for its field, or the command
// is refused with no change.
static bool parse_arg(const char *s, long lo, long hi, long &out)
{
    if (bsc::parseLong(s, lo, hi, &out))
        return true;
    Serial.print(F("Ignored: expected a whole number from "));
    Serial.print(lo);
    Serial.print(F(" to "));
    Serial.println(hi);
    return false;
}

// Exactly three gains, kp,ki,kd, each finite and in SET_PID's range (u16
// x1000 on the wire: 0 to 65.535). Only the closed loops take gains.
#if DCMT_HAS_POSITION_LOOP
static bool parse_pid_triplet(const char *s, float &kp, float &ki, float &kd)
{
    char buf[sizeof cmdBuf];
    if (strlen(s) >= sizeof buf)
        return false;
    strcpy(buf, s);
    char *field[3];
    uint8_t n = 0;
    char *p = buf;
    for (;;)
    {
        if (n == 3)
            return false;
        field[n++] = p;
        char *comma = strchr(p, ',');
        if (comma == nullptr)
            break;
        *comma = '\0';
        p = comma + 1;
    }
    if (n != 3)
        return false;
    float v[3];
    for (uint8_t i = 0; i < 3; i++)
        if (!bsc::parseFloat(field[i], 0.0f, 65.535f, &v[i]))
            return false;
    kp = v[0];
    ki = v[1];
    kd = v[2];
    return true;
}
#endif

#if DCMT_ENABLE_SPEED_LOOP
// SPEEDFF=static1,rpp1,trim1,static2,rpp2,trim2: SET_SPEED_FF's six fields
// in its order. static and trim are whole PWM 0 to 255 (trim 255: no
// bound); rpp is output RPM per PWM step, 0 to 65.535 (0: no speed term),
// kept to the wire's x1000 resolution.
static bool parse_speed_ff(const char *s, SpeedFeedforward &f1, SpeedFeedforward &f2)
{
    char buf[sizeof cmdBuf];
    if (strlen(s) >= sizeof buf)
        return false;
    strcpy(buf, s);
    char *field[6];
    uint8_t n = 0;
    char *p = buf;
    for (;;)
    {
        if (n == 6)
            return false;
        field[n++] = p;
        char *comma = strchr(p, ',');
        if (comma == nullptr)
            break;
        *comma = '\0';
        p = comma + 1;
    }
    if (n != 6)
        return false;
    SpeedFeedforward *f[2] = {&f1, &f2};
    for (uint8_t m = 0; m < 2; m++)
    {
        long pwmStatic, trim;
        float rpp;
        if (!bsc::parseLong(field[3 * m], 0, 255, &pwmStatic) ||
            !bsc::parseFloat(field[3 * m + 1], 0.0f, 65.535f, &rpp) ||
            !bsc::parseLong(field[3 * m + 2], 0, 255, &trim))
            return false;
        f[m]->pwmStatic = (uint8_t)pwmStatic;
        f[m]->rpmPerPwmX1000 = (uint16_t)(rpp * 1000.0f + 0.5f);
        f[m]->trim = (uint8_t)trim;
    }
    return true;
}
#endif

static void strupper(char *s)
{
    for (; *s; ++s)
        *s = toupper((unsigned char)*s);
}

static void printStale() { Serial.println(F("ERR: STALE, send it again")); }

static void processCommand(char *cmd, bool stale)
{
    // Trim leading/trailing whitespace in-place.
    while (*cmd == ' ' || *cmd == '\t')
        ++cmd;
    if (*cmd == '\0')
        return;
    char *end = cmd + strlen(cmd) - 1;
    while (end > cmd && (*end == ' ' || *end == '\t' || *end == '\r'))
        *end-- = '\0';

    if (*cmd == '\0')
        return;

    // A serial operator is a live master too: feed the command watchdog,
    // unless a commands-only lease is set. Ordinary input (READ included)
    // does not clear a latched trip, so a logger polling READ cannot release
    // a hold; only WDCLEAR does. An old line does not show that anyone is
    // there now.
    if (!stale)
        livenessStamp();

    uint8_t motor = 0;
    const char *value;
    // While an e-stop or a watchdog trip is held, or a motor fault is
    // latched, commands that could make a motor move are refused, as over
    // I2C (dcmt_handlers.cpp): releasing the e-stop or clearing the trip or
    // the fault resumes nothing. Engaging a brake, PID and feedforward
    // tuning, WDOG=, WDCLEAR, FAULTCLEAR and READ stay available.
    if ((estopInput.asserted() || commandWatchdog.tripped() || motorFaults != 0) &&
        (starts_with_P(cmd, PSTR("MODE=")) ||
         after_motor_P(cmd, PSTR("PWM="), motor) || after_motor_P(cmd, PSTR("POS="), motor) ||
         after_motor_P(cmd, PSTR("SPEED="), motor) ||
         strcmp_P(cmd, PSTR("BRAKE1=0")) == 0 || strcmp_P(cmd, PSTR("BRAKE2=0")) == 0))
    {
        if (estopInput.asserted())
            Serial.println(F("Ignored: e-stop held; release it, then release the brakes"));
        else if (commandWatchdog.tripped())
            Serial.println(F("Ignored: watchdog trip held; send WDCLEAR, then release the brakes"));
        else
            Serial.println(F("Ignored: motor fault latched; send FAULTCLEAR, then release the brakes"));
        return;
    }
    // Asked again: an I2C clear may have ended the hold after this pass
    // looked at it.
    if (stale || holdChanged())
    {
        printStale();
        return;
    }

    if (starts_with_P(cmd, PSTR("MODE=")))
    {
        // MODE=<m> sets both motors; MODE=<m1>,<m2> sets each (module major
        // 5, bread-crumbs-contracts#88). Both or neither, as SET_MODE does.
        char *arg = (char *)after_prefix_P(cmd, PSTR("MODE="));
        while (*arg == ' ')
            ++arg;
        strupper(arg);
        char *second = strchr(arg, ',');
        if (second)
            *second++ = '\0';

        ControlModes next[2];
        const char *names[2] = {arg, second ? second : arg};
        for (uint8_t i = 0; i < 2; i++)
        {
            if (strcmp_P(names[i], PSTR("OPEN")) == 0)
                next[i] = OPEN_LOOP;
            else if (strcmp_P(names[i], PSTR("POS")) == 0)
                next[i] = CLOSED_LOOP_POSITION;
            else if (strcmp_P(names[i], PSTR("SPEED")) == 0)
                next[i] = CLOSED_LOOP_SPEED;
            else
                next[i] = (ControlModes)0xFF;
            if (dcmt_mode_refuse_reason(next[i], i + 1) != 0)
            {
#if DCMT_ENABLE_SPEED_LOOP
                Serial.println(F("MODE options: OPEN | POS | SPEED, or <m1>,<m2>; closed needs that motor's encoder"));
#elif DCMT_HAS_POSITION_LOOP
                Serial.println(F("MODE options: OPEN | POS, or <m1>,<m2>; POS needs that motor's encoder"));
#else
                Serial.println(F("MODE options: OPEN (no encoders in this build)"));
#endif
                return;
            }
        }

        // As SET_MODE does (dcmt_handlers.cpp): leaving open loop clears that
        // motor's open-loop PWM, so a later return to open loop starts from 0.
        noInterrupts();
        slice.mode1 = next[0];
        slice.mode2 = next[1];
        if (next[0] != OPEN_LOOP)
            slice.motor1PWM = 0;
        if (next[1] != OPEN_LOOP)
            slice.motor2PWM = 0;
        interrupts();

        Serial.print(F("Mode-> "));
        printModes(Serial);
        Serial.println();
    }
    else if ((value = after_motor_P(cmd, PSTR("PWM="), motor)) != nullptr)
    {
        long v;
        if (!parse_arg(value, -255, 255, v))
            return;

        // The mode check and the write share one masked window: an I2C
        // SET_MODE between them would zero the PWM, then this would store
        // one in closed loop. The I2C handlers write the same field.
        noInterrupts();
        const bool open = (motor ? slice.mode2 : slice.mode1) == OPEN_LOOP;
        if (open)
            (motor ? slice.motor2PWM : slice.motor1PWM) = (int16_t)v;
        interrupts();
        if (!open)
        {
            Serial.print('M');
            Serial.print(motor + 1);
            Serial.print(F("PWM only valid with motor "));
            Serial.print(motor + 1);
            Serial.println(F(" in OPEN mode"));
            return;
        }
        printMotor(motor, F("PWM"), v);
    }
#if DCMT_HAS_POSITION_LOOP
    else if ((value = after_motor_P(cmd, PSTR("POS="), motor)) != nullptr)
    {
        // SET_SETPOINT's position range (bread-crumbs-contracts#73): where the float position
        // loop is exact.
        long v;
        if (!parse_arg(value, -(long)DCMT_POSITION_TARGET_MAX, (long)DCMT_POSITION_TARGET_MAX, v))
            return;
        // A new setpoint ends this motor's post-hold follow.
        noInterrupts();
        (motor ? slice.motor2PositionSetpoint : slice.motor1PositionSetpoint) = (int32_t)v;
        holdResyncMask &= (uint8_t)~(motor ? HOLD_RESYNC_M2 : HOLD_RESYNC_M1);
        interrupts();
        printMotor(motor, F("POS"), v);
    }
    else if (starts_with_P(cmd, PSTR("PIDPOS="))
#if DCMT_ENABLE_SPEED_LOOP
             || starts_with_P(cmd, PSTR("PIDSPEED="))
#endif
    )
    {
        const bool speed = cmd[3] == 'S';
        float kp = 0.0f;
        float ki = 0.0f;
        float kd = 0.0f;
        if (!parse_pid_triplet(cmd + (speed ? 9 : 7), kp, ki, kd))
        {
            const __FlashStringHelper *name = speed ? F("PIDSPEED") : F("PIDPOS");
            Serial.print(name);
            Serial.print(F(" format: "));
            Serial.print(name);
            Serial.println(F("=kp,ki,kd, each 0 to 65.535"));
            return;
        }
        // SET_PID writes these from the I2C interrupt too; mask so neither
        // motor ends up with gains from two different commands.
        noInterrupts();
        (speed ? slice.speedPid1 : slice.posPid1) = {kp, ki, kd};
        (speed ? slice.speedPid2 : slice.posPid2) = {kp, ki, kd};
        tuningsGen++;
        interrupts();
        Serial.print(speed ? F("Speed") : F("Position"));
        Serial.println(F(" PID updated"));
    }
#endif
#if DCMT_ENABLE_SPEED_LOOP
    else if ((value = after_motor_P(cmd, PSTR("SPEED="), motor)) != nullptr)
    {
        // SET_SETPOINT's speed range (bread-crumbs-contracts#73).
        long v;
        if (!parse_arg(value, -(long)DCMT_SPEED_TARGET_MAX, (long)DCMT_SPEED_TARGET_MAX, v))
            return;
        // A new setpoint ends this motor's post-hold follow.
        noInterrupts();
        (motor ? slice.motor2SpeedSetpoint : slice.motor1SpeedSetpoint) = (int16_t)v;
        holdResyncMask &= (uint8_t)~(motor ? HOLD_RESYNC_M2 : HOLD_RESYNC_M1);
        interrupts();
        printMotor(motor, F("SPEED"), v);
    }
    else if (starts_with_P(cmd, PSTR("SPEEDFF=")))
    {
        SpeedFeedforward f1, f2;
        if (!parse_speed_ff(after_prefix_P(cmd, PSTR("SPEEDFF=")), f1, f2))
        {
            Serial.println(F("SPEEDFF format: SPEEDFF=static1,rpp1,trim1,static2,rpp2,trim2; static, trim 0 to 255, rpp 0 to 65.535"));
            return;
        }
        // SET_SPEED_FF writes these from the I2C interrupt too.
        noInterrupts();
        slice.speedFf1 = f1;
        slice.speedFf2 = f2;
        tuningsGen++;
        interrupts();
        Serial.println(F("Speed feedforward updated"));
    }
#endif
    else if (strcmp_P(cmd, PSTR("BRAKE1=1")) == 0)
    {
        slice.motor1Brake = true;
        Serial.println(F("Motor1 brake engaged"));
    }
    else if (strcmp_P(cmd, PSTR("BRAKE1=0")) == 0)
    {
        noInterrupts();
        slice.motor1Brake = false;
        holdResyncMask &= (uint8_t)~HOLD_RESYNC_M1;
        interrupts();
        Serial.println(F("Motor1 brake released"));
    }
    else if (strcmp_P(cmd, PSTR("BRAKE2=1")) == 0)
    {
        slice.motor2Brake = true;
        Serial.println(F("Motor2 brake engaged"));
    }
    else if (strcmp_P(cmd, PSTR("BRAKE2=0")) == 0)
    {
        noInterrupts();
        slice.motor2Brake = false;
        holdResyncMask &= (uint8_t)~HOLD_RESYNC_M2;
        interrupts();
        Serial.println(F("Motor2 brake released"));
    }
    else if (starts_with_P(cmd, PSTR("WDOG=")))
    {
        long v;
        if (!parse_arg(after_prefix_P(cmd, PSTR("WDOG=")), 0, 65535, v))
            return;
        // Ends a commands-only lease, as the 2-byte SET_WATCHDOG does.
        watchdogCommandsOnly = false;
        commandWatchdog.arm((uint16_t)v, millis());
        Serial.print(F("WDOG-> "));
        if (v == 0)
            Serial.println(F("disarmed"));
        else
        {
            Serial.print(v);
            Serial.println(F(" ms"));
        }
    }
    else if (strcmp_P(cmd, PSTR("WDCLEAR")) == 0)
    {
        // Serial counterpart of BREAD_OP_CLEAR_WATCHDOG_TRIP: clears the trip
        // and nothing else (timeout, armed state and trip count unchanged).
        commandWatchdog.clear();
        seenTripped = false; // the lines behind this one count
        Serial.println(F("WDOG trip cleared"));
    }
    else if (strcmp_P(cmd, PSTR("FAULTCLEAR")) == 0)
    {
        // The local operator's clear, as CLEAR_FAULTS: every latched fault
        // and nothing else. The brakes stay engaged and nothing moves until
        // new commands are sent.
        motorFaults = 0;
        seenFaults = 0; // as WDCLEAR
        Serial.println(F("Faults cleared"));
    }
    else if (strcmp_P(cmd, PSTR("READ")) == 0)
    {
        printSliceState(Serial);
    }
    else if (strcmp_P(cmd, PSTR("STARVE?")) == 0)
    {
        printStarveRecord();
    }
    else
    {
        Serial.println(F("Invalid command."));
#if DCMT_HAS_POSITION_LOOP
        Serial.println(F("OFF: both motors braked. Open/Pos: MODE=OPEN|POS, M1PWM=, M2PWM=, M1POS=, M2POS=, PIDPOS=kp,ki,kd, BRAKE1=0/1, BRAKE2=0/1, WDOG=ms(0=off), WDCLEAR, FAULTCLEAR, READ"));
#else
        Serial.println(F("OFF: both motors braked. Open: MODE=OPEN, M1PWM=, M2PWM=, BRAKE1=0/1, BRAKE2=0/1, WDOG=ms(0=off), WDCLEAR, FAULTCLEAR, READ"));
#endif
#if DCMT_ENABLE_SPEED_LOOP
        Serial.println(F("Closed-loop: MODE=POS|SPEED, M1POS=, M2POS=, M1SPEED=, M2SPEED=, PIDPOS=kp,ki,kd, PIDSPEED=kp,ki,kd"));
        Serial.println(F("Speed feedforward: SPEEDFF=static1,rpp1,trim1,static2,rpp2,trim2 (rpp: RPM per PWM step)"));
#endif
    }
}

// Adds a byte to the line in hand, and follows it for an OFF at its end, in any
// case, whatever stands before it: the rest of a cut line, too much, a zero byte.
static void keep(char c)
{
    const char up = toupper((unsigned char)c);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\0')
        offMatched = offMatched == 3 ? 3 : 0;
    else if (offMatched < 3 && up == (offMatched ? 'F' : 'O'))
        offMatched++;
    else
        offMatched = up == 'O';

    if (c == '\0' || cmdIdx == sizeof(cmdBuf) - 1)
        cmdBad = true;
    else
        cmdBuf[cmdIdx++] = c;
}

// Ends the line in hand. An OFF counts however old it is: refused, it would
// leave a motor driven. True if it was one.
static bool endLine(bool stale)
{
    const bool off = offMatched == 3;
    cmdBuf[cmdIdx] = '\0';
    cmdIdx = 0;
    cmdBad = false;
    offMatched = 0;
    rxStale = false;
    if (off)
    {
        if (!stale)
            livenessStamp();
        serialOff();
        Serial.println(F("Both motors off"));
    }
    return off;
}

// A line begun before a hold began or ended must not run after it: it would
// release a brake, or clear a latch, without a new command. Only an OFF still
// counts.
static void checkStale()
{
    if (!holdChanged())
        return;
    seenOffs = motorsOffCount;
    seenEstop = estopInput.asserted();
    seenTripped = commandWatchdog.tripped();
    seenFaults = motorFaults;
    rxOld = Serial.available();
    rxStale = cmdIdx;
}

// Handles at most one complete line per call (#49). Each reply blocks once
// the transmit buffer fills, and the e-stop is sampled once per loop pass,
// so draining a burst here would hold the e-stop sample for as long as the
// burst takes to answer. The rest of the input waits for the next pass.
void serialCommands()
{
    checkStale();
    // Asked once a pass: a byte that came between two questions would be read
    // without the checks below.
    int n = Serial.available();
    // A full receive buffer may have lost bytes, and what is left can join up
    // into a command that was never sent, such as a higher PWM. So only an OFF
    // is used until the line has been idle for RX_IDLE_MS. The lost bytes may
    // have been an OFF, so both motors go off, as on an e-stop press, and again
    // if it fills up meanwhile. I2C commands still count, and can drive them.
    if (n >= SERIAL_RX_BUFFER_SIZE - 1)
    {
        serialOff();
        if (!rxOverrun)
            Serial.println(F("ERR: OVERRUN, motors off"));
        rxOverrun = true;
    }
    // Half a line would wait for ever: its rest, or just a line end, would run it
    // hours later. So it is dropped once it has waited for RX_LINE_MS. Only an OFF
    // at its end counts. 16 bits are enough: it is never older than RX_LINE_MS.
    static uint16_t lastByte = 0;
    const uint16_t now = millis();
    const bool quiet = !n && (uint16_t)(now - lastByte) >= (rxOverrun ? RX_IDLE_MS : RX_LINE_MS);
    if (n || quiet)
        lastByte = now;
    if (quiet)
    {
        if ((cmdIdx || cmdBad) && !endLine(true) && !rxOverrun)
            Serial.println(F("ERR: line cut, send it again"));
        rxOverrun = false;
        return;
    }
    while (n--)
    {
        const char c = (char)Serial.read();
        if (rxOld)
        {
            rxOld--;
            rxStale = true;
        }
        if (c != '\n')
        {
            keep(c);
            continue;
        }
        const bool bad = cmdBad;
        const bool stale = rxOverrun || rxStale;
        if (endLine(stale))
            return;
        if (rxOverrun)
            continue;
        if (!bad)
            processCommand(cmdBuf, stale);
        else if (stale)
            printStale();
        else
            Serial.println(F("ERR: line too long"));
        return;
    }
}
