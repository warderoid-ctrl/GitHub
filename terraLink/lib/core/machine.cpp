#include "machine.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace tl
{
namespace
{
    enum { RT_HOLD = 1, RT_RESUME = 2, RT_RESET = 4, RT_JOG_CANCEL = 8 };

    // Never let more than this much motion sit in the EBB unplayed: it is
    // how long a feed hold or jog cancel takes to be felt.
    const uint32_t MAX_LEAD_MS = 60;
    // Lines are only taken while the queue could still hold a whole arc.
    const int ARC_MAX_SEGMENTS = 200;
    const int ROOM_NEEDED = ARC_MAX_SEGMENTS + 8;
    // The EBB's limit is 25 kHz per motor; stay a little inside it.
    const float MAX_STEPS_PER_MS = 24.0f;

    // Pen-lift servo ranges and speeds, in the EBB's units of 1/12 MHz.
    // These reproduce what the plotter's own software sends: 60% / 30%
    // heights and 75% / 50% rates give SC,4,20641 SC,5,15248 SC,11,1618
    // SC,12,1079 for the standard servo and SC,4,9720 SC,5,7560 SC,11,231
    // SC,12,154 for the brushless one.
    struct Servo { int min, max; float rateK; int frameMs; int pin; int rp; int channels; };
    const Servo SERVOS[2] = {
        {9855, 27831, 21.576f, 24, 1, 4, 8}, // standard: 8 channels x 3 ms
        {5400, 12600, 3.08f, 3, 2, 5, 1},    // narrow-band brushless
    };

    float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

Machine::Machine(Hal &hal, Config &cfg) : hal_(hal), cfg_(cfg), ebb_(hal)
{
    for (int i = 0; i < MAX_CLIENTS; i++) clients_[i] = {false, 0, 0};
    planner_.reset(0, 0);
}

// ------------------------------------------------------------- clients

void Machine::emitTo(int client, const char *text)
{
    if (client >= 0) hal_.emit(client, text);
}

void Machine::message(const char *text) { hal_.emit(-1, text); }

bool Machine::submitLine(int client, const char *line)
{
    bool ok = false;
    hal_.lock();
    if (inCount_ < INBOX)
    {
        Line &l = inbox_[(inHead_ + inCount_) % INBOX];
        l.client = (int8_t)client;
        strncpy(l.text, line, LINE_LEN - 1);
        l.text[LINE_LEN - 1] = '\0';
        inCount_++;
        ok = true;
    }
    hal_.unlock();
    return ok;
}

void Machine::realtime(int client, uint8_t byte)
{
    hal_.lock();
    switch (byte)
    {
        case '?': if (client >= 0 && client < MAX_CLIENTS) statusReq_ |= 1u << client; break;
        case '!': rt_ |= RT_HOLD; break;
        case '~': rt_ |= RT_RESUME; break;
        case 0x18: rt_ |= RT_RESET; break;
        case 0x85: rt_ |= RT_JOG_CANCEL; break;
        default: break;
    }
    hal_.unlock();
}

void Machine::clientOpened(int client)
{
    if (client < 0 || client >= MAX_CLIENTS) return;
    hal_.lock();
    clients_[client] = {true, 0, 0};
    hal_.unlock();
}

void Machine::clientClosed(int client)
{
    if (client < 0 || client >= MAX_CLIENTS) return;
    hal_.lock();
    clients_[client].open = false;
    clients_[client].interval = 0;
    hal_.unlock();
}

bool Machine::popLine(Line &out)
{
    bool got = false;
    hal_.lock();
    if (inCount_ > 0)
    {
        out = inbox_[inHead_];
        inHead_ = (inHead_ + 1) % INBOX;
        inCount_--;
        got = true;
    }
    hal_.unlock();
    return got;
}

// ------------------------------------------------------------- status

bool Machine::busy() { return (int32_t)(busyUntil_ - hal_.millis()) > 0; }

const char *Machine::stateName()
{
    if (alarm_ != ALARM_NONE) return "Alarm";
    if (holding_) return held_ ? "Hold:0" : "Hold:1";
    if (homing_) return "Home";
    if (jobActive_) return "Run";
    if (moving()) return jogging_ ? "Jog" : "Run";
    return "Idle";
}

void Machine::report(char *out, size_t max)
{
    char sd[LINE_LEN + 24] = "";
    if (jobActive_)
    {
        float pct = jobSize_ ? 100.0f * hal_.jobPos() / jobSize_ : 0;
        if (jobEof_ || pct > 100) pct = 100;
        snprintf(sd, sizeof(sd), "|SD:%.2f,%s", pct, jobName_);
    }
    snprintf(out, max, "<%s|MPos:%.3f,%.3f,%.3f|FS:%d,0|WCO:%.3f,%.3f,%.3f%s>", stateName(),
             planner_.x(), planner_.y(), z_, (int)(planner_.speed() * 60.0f), wco_[0], wco_[1], wco_[2], sd);
}

void Machine::serviceReports()
{
    uint32_t now = hal_.millis();
    uint32_t req;
    hal_.lock();
    req = statusReq_;
    statusReq_ = 0;
    hal_.unlock();

    char line[LINE_LEN + 160];
    bool built = false;
    for (int i = 0; i < MAX_CLIENTS; i++)
    {
        Client &c = clients_[i];
        if (!c.open) continue;
        bool due = c.interval && now - c.last >= c.interval;
        if (!due && !(req & (1u << i))) continue;
        if (!built) report(line, sizeof(line));
        built = true;
        hal_.emit(i, line);
        if (due) c.last = now;
    }
}

// ------------------------------------------------------------- plotter link

void Machine::homeXY(float &x, float &y) const
{
    x = 0;
    y = cfg_.flipY ? cfg_.travelY : 0;
}

int Machine::servoFor(float z) const
{
    float t = clampf(z / cfg_.penUpZ, 0, 1);
    return servoDownPos_ + (int)lroundf(t * (servoUpPos_ - servoDownPos_));
}

void Machine::applyConfig()
{
    configDirty_ = false;
    planner_.configure(cfg_.cornering, cfg_.sliceMs);
    if (cfg_.servoType > 1) cfg_.servoType = 0;
    if (cfg_.penUpZ < 0.5f) cfg_.penUpZ = 0.5f;
    const Servo &s = SERVOS[cfg_.servoType];
    float span = (float)(s.max - s.min);
    servoUpPos_ = s.min + (int)lroundf(span * clampf(cfg_.penUpPct, 0, 100) / 100.0f);
    servoDownPos_ = s.min + (int)lroundf(span * clampf(cfg_.penDownPct, 0, 100) / 100.0f);
    rateUp_ = (int)lroundf(s.rateK * clampf(cfg_.penRateUpPct, 1, 100));
    rateDown_ = (int)lroundf(s.rateK * clampf(cfg_.penRateDownPct, 1, 100));
    if (rateUp_ < 1) rateUp_ = 1;
    if (rateDown_ < 1) rateDown_ = 1;
    if (!ebbUp_) return;

    char c[40];
    snprintf(c, sizeof(c), "SC,8,%d", s.channels);
    bool ok = ebb_.cmd(c);
    snprintf(c, sizeof(c), "SC,4,%d", servoUpPos_);
    ok = ok && ebb_.cmd(c);
    snprintf(c, sizeof(c), "SC,5,%d", servoDownPos_);
    ok = ok && ebb_.cmd(c);
    snprintf(c, sizeof(c), "SC,11,%d", rateUp_);
    ok = ok && ebb_.cmd(c);
    snprintf(c, sizeof(c), "SC,12,%d", rateDown_);
    ok = ok && ebb_.cmd(c);
    if (!ok) ebbFailed();
}

void Machine::linkUp()
{
    ebb_.resetInput();
    // The first command after plugging in can meet a half-open port.
    bool got = false;
    for (int i = 0; i < 3 && !got; i++) got = ebb_.cmd("V", Ebb::DATA_ONLY, version_, sizeof(version_), 700);
    if (!got) return; // not answering yet: try again on the next pass

    ebbUp_ = true;
    qcWorks_ = true;
    motorsOn_ = false;
    sentA_ = sentB_ = 0;
    float hx, hy;
    homeXY(hx, hy);
    planner_.reset(hx, hy);
    busyUntil_ = hal_.millis();

    // Motors off, so the carriage can be put at home by hand; the first
    // move switches them on and calls that spot home.
    ebb_.cmd("EM,0,0");
    applyConfig();
    if (!ebbUp_) return;
    servoPos_ = servoDownPos_; // unknown: assume the long way, so the delay is enough
    z_ = planZ_ = 0;
    sendPen(cfg_.penUpZ, true);
    planZ_ = z_;
    if (!ebbUp_) return;

    alarm_ = ALARM_NONE;
    char msg[96];
    snprintf(msg, sizeof(msg), "[MSG:INFO: Plotter connected: %.60s]", version_);
    message(msg);
}

void Machine::linkDown(const char *why)
{
    ebbUp_ = false;
    motorsOn_ = false;
    alarm_ = ALARM_NO_EBB;
    float x = planner_.x(), y = planner_.y();
    planner_.reset(x, y);
    endJob();
    holding_ = held_ = cancelling_ = jogging_ = homing_ = false;
    busyUntil_ = hal_.millis();
    message(why);
}

void Machine::ebbFailed()
{
    if (!ebbUp_) return;
    char msg[96];
    snprintf(msg, sizeof(msg), "[MSG:ERR: Plotter: %.60s]", ebb_.lastError());
    linkDown(msg);
}

bool Machine::powerOk()
{
    if (!qcWorks_) return true;
    char data[32];
    if (!ebb_.cmd("QC", Ebb::OK, data, sizeof(data), 500))
    {
        qcWorks_ = false; // a board that doesn't answer QC: don't keep asking
        return true;
    }
    // "current,voltage" as ADC readings; the plotter's own software calls
    // anything under 250 "power supply not connected".
    const char *comma = strchr(data, ',');
    if (!comma) return true;
    return atoi(comma + 1) >= 250;
}

void Machine::serviceLink()
{
    bool present = hal_.ebbPresent();
    if (present && !ebbUp_) linkUp();
    else if (!present && ebbUp_) linkDown("[MSG:ERR: Plotter unplugged (USB)]");
    if (!ebbUp_) return;

    if (configDirty_ && !moving() && !jobActive_) applyConfig();

    if (testPen_ && !moving() && !jobActive_)
    {
        planPen(testPen_ == 1 ? cfg_.penUpZ : 0);
        testPen_ = 0;
    }

    // With the motor supply unplugged the EBB still answers and "moves",
    // and the carriage stays put: check before position is silently lost.
    uint32_t now = hal_.millis();
    if (!moving() && !jobActive_ && now - lastPowerCheck_ >= 2000)
    {
        lastPowerCheck_ = now;
        if (alarm_ == ALARM_NONE && !powerOk())
        {
            alarm_ = ALARM_NO_POWER;
            motorsOn_ = false;
            message("[MSG:ERR: Plotter has no motor power]");
        }
    }
}

bool Machine::enableMotors()
{
    if (motorsOn_) return true;
    if (!powerOk())
    {
        alarm_ = ALARM_NO_POWER;
        message("[MSG:ERR: Plotter has no motor power]");
        return false;
    }
    // 1/16 microstepping on both. Also zeroes the EBB's step counters:
    // this spot is now home.
    if (!ebb_.cmd("EM,1,1"))
    {
        ebbFailed();
        return false;
    }
    motorsOn_ = true;
    sentA_ = sentB_ = 0;
    float hx, hy;
    homeXY(hx, hy);
    planner_.reset(hx, hy);
    return true;
}

int Machine::ready()
{
    if (alarm_ != ALARM_NONE || !ebbUp_) return 9;
    if (!motorsOn_ && !enableMotors()) return 9;
    return 0;
}

// ------------------------------------------------------------- sending

bool Machine::sendMove(float x, float y, uint32_t ms)
{
    float py = cfg_.flipY ? cfg_.travelY - y : y;
    long a = lroundf(x * cfg_.stepsPerMm), b = lroundf(py * cfg_.stepsPerMm);
    long da = a - sentA_, db = b - sentB_;
    if (da == 0 && db == 0) return true;

    // XM takes the move in X and Y and does the AxiDraw's mixing itself:
    // motor 1 turns A+B steps, motor 2 A-B.
    long m1 = labs(da + db), m2 = labs(da - db);
    long most = m1 > m2 ? m1 : m2;
    uint32_t least = (uint32_t)ceilf(most / MAX_STEPS_PER_MS);
    if (ms < least) ms = least;
    if (ms < 1) ms = 1;

    char c[48];
    snprintf(c, sizeof(c), "XM,%lu,%ld,%ld", (unsigned long)ms, da, db);
    if (!ebb_.cmd(c, Ebb::OK, nullptr, 0, ms + 2000))
    {
        ebbFailed();
        return false;
    }
    sentA_ = a;
    sentB_ = b;
    uint32_t now = hal_.millis();
    if ((int32_t)(busyUntil_ - now) < 0) busyUntil_ = now;
    busyUntil_ += ms;
    return true;
}

bool Machine::sendDwell(uint32_t ms)
{
    while (ms > 0)
    {
        uint32_t part = ms > 50000 ? 50000 : ms;
        char c[32];
        snprintf(c, sizeof(c), "SM,%lu,0,0", (unsigned long)part);
        if (!ebb_.cmd(c, Ebb::OK, nullptr, 0, part + 2000))
        {
            ebbFailed();
            return false;
        }
        uint32_t now = hal_.millis();
        if ((int32_t)(busyUntil_ - now) < 0) busyUntil_ = now;
        busyUntil_ += part;
        ms -= part;
    }
    return true;
}

// `queued`: in step with the motion already sent (the EBB queues it behind
// that). Otherwise now, ahead of anything queued -- for lifting on a hold.
bool Machine::sendPen(float z, bool queued)
{
    const Servo &s = SERVOS[cfg_.servoType];
    z = clampf(z, 0, cfg_.penUpZ);
    int target = servoFor(z);
    bool up = target > servoPos_;
    int rate = up ? rateUp_ : rateDown_;
    uint32_t ms = (uint32_t)(labs((long)target - servoPos_) / (float)rate * s.frameMs) + cfg_.penSettleMs;

    char c[48];
    if (target == servoUpPos_) snprintf(c, sizeof(c), "SP,1,%lu,%d", (unsigned long)ms, s.pin);
    else if (target == servoDownPos_) snprintf(c, sizeof(c), "SP,0,%lu,%d", (unsigned long)ms, s.pin);
    else snprintf(c, sizeof(c), "S2,%d,%d,%d,%lu", target, s.rp, rate, (unsigned long)ms);
    (void)queued;
    if (!ebb_.cmd(c, Ebb::OK, nullptr, 0, ms + 2000))
    {
        ebbFailed();
        return false;
    }
    servoPos_ = target;
    z_ = z;
    uint32_t now = hal_.millis();
    if ((int32_t)(busyUntil_ - now) < 0) busyUntil_ = now;
    busyUntil_ += ms;
    return true;
}

// ------------------------------------------------------------- planning

void Machine::planPen(float z)
{
    z = clampf(z, 0, cfg_.penUpZ);
    if (fabsf(z - planZ_) < 1e-4f) return;
    planner_.addPen(z);
    planZ_ = z;
}

int Machine::planXY(float x, float y, bool rapid, float feed)
{
    // Nothing stops an AxiDraw at the end of its travel but the frame.
    x = clampf(x, 0, cfg_.travelX);
    y = clampf(y, 0, cfg_.travelY);
    bool down = penIsDownPlanned();
    float vmax = down ? cfg_.speedDown : cfg_.speedUp;
    float v = (rapid || feed <= 0 || feed > vmax) ? vmax : feed;
    planner_.addLine(x, y, v, down ? cfg_.accelDown : cfg_.accelUp);
    return 0;
}

// ------------------------------------------------------------- G-code

int Machine::execGcode(const char *line, bool jog)
{
    bool abs = jog ? true : abs_, inch = jog ? false : inch_;
    int motion = jog ? 1 : motion_;
    float feed = jog ? 0 : feed_;
    float val[26];
    uint32_t have = 0;
    bool g53 = false, dwell = false, g10 = false, g92 = false, g28 = false;
    bool motorsOff = false, pause = false;
    int penM = -1;

    for (const char *p = line; *p;)
    {
        char c = (char)toupper((unsigned char)*p);
        if (c == ' ' || c == '\t' || c == '%') { p++; continue; }
        if (c == ';') break;
        if (c == '(')
        {
            while (*p && *p != ')') p++;
            if (*p) p++;
            continue;
        }
        if (c < 'A' || c > 'Z') return 2;
        char *end;
        float num = strtof(p + 1, &end);
        if (end == p + 1) return 2;
        p = end;

        if (c == 'G')
        {
            switch ((int)lroundf(num * 10))
            {
                case 0: motion = 0; break;
                case 10: motion = 1; break;
                case 20: motion = 2; break;
                case 30: motion = 3; break;
                case 40: dwell = true; break;
                case 100: g10 = true; break;
                case 200: inch = true; break;
                case 210: inch = false; break;
                case 280: g28 = true; break;
                case 530: g53 = true; break;
                case 900: abs = true; break;
                case 910: abs = false; break;
                case 920: g92 = true; break;
                default: break; // plane, offsets, feed mode: nothing to do on a plotter
            }
        }
        else if (c == 'M')
        {
            switch ((int)num)
            {
                case 0: case 1: pause = true; break;
                case 3: case 4: penM = 1; break; // laser-style G-code: "tool on" is pen down
                case 5: penM = 0; break;
                case 18: case 84: motorsOff = true; break;
                default: break;
            }
        }
        else if (c != 'N')
        {
            val[c - 'A'] = num;
            have |= 1u << (c - 'A');
        }
    }
#define HAVE(ch) (have & (1u << ((ch) - 'A')))
#define VAL(ch) (val[(ch) - 'A'])
    float unit = inch ? 25.4f : 1.0f;

    if (HAVE('F')) feed = VAL('F') * unit / 60.0f;
    if (!jog)
    {
        abs_ = abs;
        inch_ = inch;
        motion_ = motion;
        feed_ = feed;
    }

    if (dwell)
    {
        // FluidNC's G4 P is in seconds.
        if (HAVE('P') && VAL('P') > 0) planner_.addDwell((uint32_t)(VAL('P') * 1000.0f));
        return 0;
    }

    float plan[3] = {planner_.planX(), planner_.planY(), planZ_};
    static const char AX[3] = {'X', 'Y', 'Z'};

    if (g10 || g92)
    {
        // G10 L20 and G92: "where the machine will be is this, in work
        // coordinates". G10 L2 sets the offset outright.
        bool direct = g10 && HAVE('L') && (int)VAL('L') == 2;
        for (int i = 0; i < 3; i++)
            if (HAVE(AX[i])) wco_[i] = direct ? VAL(AX[i]) * unit : plan[i] - VAL(AX[i]) * unit;
        return 0;
    }

    if (penM >= 0)
    {
        if (int e = ready()) return e;
        planPen(penM ? 0 : cfg_.penUpZ);
    }
    if (pause) rt_ |= RT_HOLD;
    if (motorsOff)
    {
        planner_.addMotorsOff();
        return 0;
    }

    if (g28)
    {
        if (int e = ready()) return e;
        float hx, hy;
        homeXY(hx, hy);
        planPen(cfg_.penUpZ);
        return planXY(hx, hy, true, 0);
    }

    if (!HAVE('X') && !HAVE('Y') && !HAVE('Z')) return 0;
    if (int e = ready()) return e;
    if (jog && feed <= 0) return 22;
    // ready() may have just switched the motors on, which moves home here.
    plan[0] = planner_.planX();
    plan[1] = planner_.planY();

    float target[3];
    for (int i = 0; i < 3; i++)
    {
        if (!HAVE(AX[i])) target[i] = plan[i];
        else if (!abs) target[i] = plan[i] + VAL(AX[i]) * unit;
        else target[i] = VAL(AX[i]) * unit + (g53 ? 0 : wco_[i]);
    }
    target[2] = clampf(target[2], 0, cfg_.penUpZ);

    // A lift comes before the move and a drop after it, so a line that
    // does both never drags the pen.
    bool rising = target[2] > plan[2];
    if (HAVE('Z') && rising) planPen(target[2]);

    if (HAVE('X') || HAVE('Y'))
    {
        if (motion == 2 || motion == 3)
        {
            if (!HAVE('I') && !HAVE('J')) return 20; // radius-form arcs aren't supported
            float ci = HAVE('I') ? VAL('I') * unit : 0, cj = HAVE('J') ? VAL('J') * unit : 0;
            float cx = plan[0] + ci, cy = plan[1] + cj;
            float r = sqrtf(ci * ci + cj * cj);
            if (r < 1e-3f) return 33;
            float a0 = atan2f(plan[1] - cy, plan[0] - cx);
            float a1 = atan2f(target[1] - cy, target[0] - cx);
            float sweep = a1 - a0;
            const float TWO_PI = 6.2831853f;
            if (motion == 2) { if (sweep >= -1e-5f) sweep -= TWO_PI; }
            else if (sweep <= 1e-5f) sweep += TWO_PI;
            // Segments short enough to stay within 0.01 mm of the arc.
            float segLen = 2.0f * sqrtf(0.01f * (2.0f * r - 0.01f));
            int n = (int)ceilf(fabsf(sweep) * r / (segLen > 0.05f ? segLen : 0.05f));
            if (n < 1) n = 1;
            if (n > ARC_MAX_SEGMENTS) n = ARC_MAX_SEGMENTS;
            for (int i = 1; i < n; i++)
            {
                float a = a0 + sweep * i / n;
                planXY(cx + r * cosf(a), cy + r * sinf(a), false, feed);
            }
            planXY(target[0], target[1], false, feed);
        }
        else planXY(target[0], target[1], motion == 0, feed);
    }

    if (HAVE('Z') && !rising) planPen(target[2]);
    return 0;
#undef HAVE
#undef VAL
}

// ------------------------------------------------------------- $ commands

int Machine::startJob(const char *path)
{
    if (jobActive_ || moving() || holding_) return 8;
    if (int e = ready()) return e;
    char full[LINE_LEN + 2];
    snprintf(full, sizeof(full), "%s%s", path[0] == '/' ? "" : "/", path);
    if (!hal_.jobOpen(full, jobSize_)) return 60;
    snprintf(jobName_, sizeof(jobName_), "%s", path);
    jobActive_ = true;
    jobEof_ = false;
    jobLine_ = 0;
    // A file starts from a known state, whatever was typed before it.
    abs_ = true;
    inch_ = false;
    motion_ = 0;
    return 0;
}

void Machine::endJob()
{
    if (!jobActive_) return;
    if (!jobEof_) hal_.jobClose();
    jobActive_ = false;
    jobEof_ = false;
}

int Machine::execSystem(char *line)
{
    // Commands are case-insensitive; what follows an '=' (a file name) isn't.
    char name[24];
    size_t n = 0;
    while (line[n] && line[n] != '=' && n < sizeof(name) - 1)
    {
        name[n] = (char)toupper((unsigned char)line[n]);
        n++;
    }
    name[n] = '\0';
    const char *arg = line[n] == '=' ? line + n + 1 : "";

    if (!strcmp(name, "$X"))
    {
        if (alarm_ == ALARM_NO_POWER && ebbUp_ && powerOk()) alarm_ = ALARM_NONE;
        if (alarm_ == ALARM_NO_EBB) message("[MSG:ERR: No plotter on USB]");
        else if (alarm_ == ALARM_NO_POWER) message("[MSG:ERR: Plotter has no motor power]");
        else message("[MSG:INFO: Caution: Unlocked]");
        return 0;
    }
    if (!strcmp(name, "$H"))
    {
        if (alarm_ != ALARM_NONE) return 9;
        if (jobActive_ || holding_ || moving()) return 8;
        if (int e = ready()) return e;
        float hx, hy;
        homeXY(hx, hy);
        planPen(cfg_.penUpZ);
        planXY(hx, hy, true, 0);
        // Shown for a moment even when already home: a pendant sequencing
        // against the status reports (terraDial's park and spirograph)
        // waits to see homing start before it waits for it to end.
        homing_ = true;
        homeShownUntil_ = hal_.millis() + 400;
        return 0;
    }
    if (!strcmp(name, "$J"))
    {
        if (alarm_ != ALARM_NONE) return 9;
        if (jobActive_ || holding_ || homing_ || (moving() && !jogging_)) return 8;
        int e = execGcode(arg, true);
        if (!e && !planner_.empty()) jogging_ = true;
        return e;
    }
    if (!strcmp(name, "$SD/RUN")) return startJob(arg);
    if (!strcmp(name, "$SD/DELETE"))
    {
        char full[LINE_LEN + 2];
        snprintf(full, sizeof(full), "%s%s", arg[0] == '/' ? "" : "/", arg);
        return hal_.fileDelete(full) ? 0 : 60;
    }
    if (!strcmp(name, "$MD") || !strcmp(name, "$MOTOR/DISABLE"))
    {
        planner_.addMotorsOff();
        return 0;
    }
    if (!strcmp(name, "$ME") || !strcmp(name, "$MOTOR/ENABLE")) return ready();
    // Anything else ($Report/Interval is taken earlier, per client) is a
    // FluidNC setting or query with no meaning here: accept it quietly.
    return 0;
}

int Machine::execute(char *line)
{
    while (*line == ' ' || *line == '\t') line++;
    size_t len = strlen(line);
    while (len && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) line[--len] = '\0';
    if (!len) return 0;
    if (line[0] == '$') return execSystem(line);
    if (line[0] == '[') return 0; // [ESPxxx] commands arriving over the socket
    if (alarm_ != ALARM_NONE) return 9;
    return execGcode(line, false);
}

// ------------------------------------------------------------- servicing

void Machine::softReset()
{
    // Stop now. ES drops whatever the EBB had queued; QS then says where
    // the motors actually are, so position survives the stop.
    if (ebbUp_)
    {
        bool wasMoving = moving();
        char data[48];
        if (!ebb_.cmd("ES", Ebb::OK, data, sizeof(data))) { ebbFailed(); }
        else if (motorsOn_ && wasMoving && ebb_.cmd("QS", Ebb::OK, data, sizeof(data)))
        {
            long m1 = 0, m2 = 0;
            if (sscanf(data, "%ld,%ld", &m1, &m2) == 2)
            {
                sentA_ = (m1 + m2) / 2;
                sentB_ = (m1 - m2) / 2;
                float x = sentA_ / cfg_.stepsPerMm, py = sentB_ / cfg_.stepsPerMm;
                planner_.reset(x, cfg_.flipY ? cfg_.travelY - py : py);
            }
        }
        else planner_.reset(planner_.x(), planner_.y());
    }
    else planner_.reset(planner_.x(), planner_.y());

    busyUntil_ = hal_.millis();
    endJob();
    holding_ = held_ = liftedForHold_ = cancelling_ = jogging_ = homing_ = false;
    hal_.lock();
    inCount_ = 0;
    rt_ = 0;
    hal_.unlock();
    abs_ = true;
    inch_ = false;
    motion_ = 0;
    if (ebbUp_)
    {
        planZ_ = z_;
        sendPen(cfg_.penUpZ, false);
        planZ_ = z_;
    }
}

bool Machine::serviceRealtime()
{
    uint8_t rt;
    hal_.lock();
    rt = rt_;
    rt_ = 0;
    hal_.unlock();
    if (!rt) return false;

    if (rt & RT_RESET)
    {
        softReset();
        return true;
    }
    if (rt & RT_JOG_CANCEL)
    {
        if (jogging_ && !planner_.empty() && !holding_)
        {
            cancelling_ = true;
            planner_.requestStop();
        }
    }
    if (rt & RT_HOLD)
    {
        if (!holding_ && !cancelling_ && (jobActive_ || moving()))
        {
            if (jogging_ && !jobActive_)
            {
                // A hold during a jog just ends the jog, as on FluidNC.
                cancelling_ = true;
            }
            else holding_ = true;
            held_ = false;
            planner_.requestStop();
        }
    }
    if (rt & RT_RESUME)
    {
        if (holding_ && held_)
        {
            if (liftedForHold_ && ebbUp_) sendPen(heldZ_, false);
            liftedForHold_ = false;
            holding_ = held_ = false;
            planner_.resume();
        }
    }
    return true;
}

bool Machine::serviceInbox()
{
    bool work = false;
    for (;;)
    {
        // Taking a line means answering it, so nothing is taken that can't
        // be dealt with yet: that wait is what paces a sender.
        if (cancelling_ || planner_.freeSlots() < ROOM_NEEDED) break;
        Line l;
        hal_.lock();
        bool have = inCount_ > 0;
        bool motionLine = have && inbox_[inHead_].text[0] != '$';
        hal_.unlock();
        if (!have) break;
        if (holding_ && motionLine) break;
        if (!popLine(l)) break;
        work = true;

        // Auto-reporting belongs to the client that asked for it.
        if (!strncasecmp(l.text, "$Report/Interval=", 17) || !strncasecmp(l.text, "$RI=", 4))
        {
            int ms = atoi(strchr(l.text, '=') + 1);
            if (l.client >= 0 && l.client < MAX_CLIENTS)
                clients_[l.client].interval = ms <= 0 ? 0 : (ms < 50 ? 50 : (uint32_t)ms);
            emitTo(l.client, "ok");
            continue;
        }

        int e;
        if (jobActive_ && l.text[0] != '$') e = 8; // a file has the machine
        else e = execute(l.text);
        if (e)
        {
            char err[16];
            snprintf(err, sizeof(err), "error:%d", e);
            emitTo(l.client, err);
        }
        else emitTo(l.client, "ok");
    }
    return work;
}

bool Machine::serviceJob()
{
    if (!jobActive_) return false;
    bool work = false;
    while (!jobEof_ && !holding_ && planner_.freeSlots() >= ROOM_NEEDED)
    {
        char line[LINE_LEN];
        int n = hal_.jobReadLine(line, sizeof(line));
        if (n < 0)
        {
            hal_.jobClose();
            jobEof_ = true;
            break;
        }
        work = true;
        jobLine_++;
        int e = execute(line);
        if (e)
        {
            char msg[80];
            snprintf(msg, sizeof(msg), "[MSG:ERR: %.30s line %lu: error:%d]", jobName_, (unsigned long)jobLine_, e);
            message(msg);
            if (e == 9)
            {
                endJob();
                return true;
            }
        }
    }
    if (jobEof_ && !moving() && !holding_)
    {
        // Never leave the pen sitting on the paper at the end of a file.
        if (penIsDownPlanned() && ebbUp_)
        {
            planPen(cfg_.penUpZ);
            return true;
        }
        jobActive_ = false;
        jobEof_ = false;
        work = true;
    }
    return work;
}

bool Machine::serviceMotion()
{
    if (!ebbUp_) return false;
    if (held_) return false;
    uint32_t now = hal_.millis();
    if ((int32_t)(busyUntil_ - now) > (int32_t)MAX_LEAD_MS) return false;

    Slice s;
    if (!planner_.next(s))
    {
        if (planner_.stopped() && !busy())
        {
            if (cancelling_)
            {
                planner_.reset(planner_.x(), planner_.y());
                cancelling_ = false;
                jogging_ = false;
                return true;
            }
            if (holding_ && !held_)
            {
                held_ = true;
                // Parked with the pen down, ink bleeds into the paper.
                heldZ_ = z_;
                if (z_ < cfg_.penUpZ - 1e-3f)
                {
                    sendPen(cfg_.penUpZ, false);
                    liftedForHold_ = true;
                }
                return true;
            }
        }
        if (planner_.empty() && !busy())
        {
            jogging_ = false;
            if ((int32_t)(hal_.millis() - homeShownUntil_) >= 0) homing_ = false;
        }
        return false;
    }

    switch (s.kind)
    {
        case Slice::MOVE: sendMove(s.x, s.y, s.ms); break;
        case Slice::PEN: sendPen(s.z, true); break;
        case Slice::DWELL: sendDwell(s.ms); break;
        case Slice::MOTORS_OFF:
            // Queued by the EBB behind the motion already sent.
            if (!ebb_.cmd("EM,0,0", Ebb::OK, nullptr, 0, 5000)) ebbFailed();
            motorsOn_ = false;
            planner_.reset(planner_.x(), planner_.y());
            break;
    }
    return true;
}

bool Machine::step()
{
    serviceLink();
    bool work = serviceRealtime();
    work |= serviceInbox();
    work |= serviceJob();
    work |= serviceMotion();
    serviceReports();
    return work;
}
} // namespace tl
