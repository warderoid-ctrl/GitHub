#pragma once
#include "ebb.h"
#include "planner.h"
#include "tl_hal.h"

namespace tl
{
// A FluidNC-shaped machine with an AxiDraw or NextDraw underneath.
//
// To a client (terraDial, terraForge) it reads and answers the way FluidNC
// does: G-code and $ commands in, one "ok" or "error:N" per line, realtime
// bytes, "<Idle|MPos:...>" status reports. Underneath it plans the motion
// and drives the plotter's EBB.
//
// What an AxiDraw can't do, and what happens instead:
//  - No limit switches. Home is wherever the carriage sat when the motors
//    were switched on, as with the plotter's own software. $H lifts the pen
//    and returns there. Switching the motors off ($MD, M18) lets the
//    carriage be moved by hand; the next move makes that spot home.
//  - No Z axis. Z is the pen: Z <= 0 down, Z >= penUpZ up, between the two
//    a height in between.
//  - Nothing stops the carriage at the end of its travel, so every move is
//    clipped to the configured travel.
//
// THREADING: step() does blocking serial I/O and runs on its own task.
// submitLine(), realtime() and clientOpened/Closed() may be called from any
// other task.
class Machine
{
public:
    static const int MAX_CLIENTS = 8;
    static const int LINE_LEN = 256;

    Machine(Hal &hal, Config &cfg);

    // False if the inbox is full (the caller should answer error:8).
    // client < 0: nobody to answer (HTTP /command).
    bool submitLine(int client, const char *line);
    void realtime(int client, uint8_t byte);
    void clientOpened(int client);
    void clientClosed(int client);
    // The Config was edited: take it up at the next idle moment.
    void configChanged() { configDirty_ = true; }

    // One turn of the machine. False if there was nothing to do, so the
    // caller can sleep a millisecond.
    bool step();

    void report(char *out, size_t max);
    const char *stateName();
    const char *ebbVersion() const { return version_; }
    bool plotterReady() const { return ebbUp_; }
    // Raise or lower the pen now, for the setup page's test buttons.
    void testPen(bool up) { testPen_ = up ? 1 : 2; }

private:
    Hal &hal_;
    Config &cfg_;
    Ebb ebb_;
    Planner planner_;

    // ---- inbox ----
    struct Line { int8_t client; char text[LINE_LEN]; };
    static const int INBOX = 24;
    Line inbox_[INBOX];
    int inHead_ = 0, inCount_ = 0;
    volatile uint8_t rt_ = 0; // RT_* bits
    volatile uint32_t statusReq_ = 0; // bit per client
    volatile bool configDirty_ = true;
    volatile uint8_t testPen_ = 0;

    struct Client { bool open; uint32_t interval; uint32_t last; };
    Client clients_[MAX_CLIENTS];

    // ---- plotter ----
    enum Alarm { ALARM_NONE, ALARM_NO_EBB, ALARM_NO_POWER };
    Alarm alarm_ = ALARM_NO_EBB;
    bool ebbUp_ = false;
    bool motorsOn_ = false;
    bool qcWorks_ = true;
    char version_[64] = "";
    long sentA_ = 0, sentB_ = 0; // steps sent since the motors were enabled
    uint32_t busyUntil_ = 0;     // when what's been sent will have finished
    uint32_t lastPowerCheck_ = 0;
    int servoPos_ = 0, servoUpPos_ = 0, servoDownPos_ = 0;
    int rateUp_ = 0, rateDown_ = 0;
    float z_ = 0;     // where the pen is
    float planZ_ = 0; // where it will be when the queue has run
    float heldZ_ = 0; // where it was when a feed hold lifted it

    // ---- state ----
    bool jogging_ = false, homing_ = false;
    uint32_t homeShownUntil_ = 0;
    bool holding_ = false, held_ = false, liftedForHold_ = false;
    bool cancelling_ = false;
    bool jobActive_ = false, jobEof_ = false;
    char jobName_[LINE_LEN] = "";
    uint32_t jobSize_ = 0;
    uint32_t jobLine_ = 0;

    // ---- G-code modal state ----
    bool abs_ = true, inch_ = false;
    int motion_ = 0;
    float feed_ = 0; // mm/s
    float wco_[3] = {0, 0, 0};

    void emitTo(int client, const char *text);
    void message(const char *text);

    bool popLine(Line &out);
    bool serviceRealtime();
    bool serviceInbox();
    bool serviceJob();
    bool serviceMotion();
    void serviceLink();
    void serviceReports();

    int execute(char *line);
    int execSystem(char *line);
    int execGcode(const char *line, bool jog);
    int startJob(const char *path);
    void endJob();
    void softReset();

    bool busy();
    bool moving() { return !planner_.empty() || busy(); }
    bool penIsDownPlanned() const { return planZ_ < cfg_.penUpZ * 0.5f; }
    int ready(); // 0, or the error code for "can't move now"
    bool enableMotors();
    bool powerOk();
    void linkUp();
    void linkDown(const char *why);
    void applyConfig();
    void homeXY(float &x, float &y) const;
    void planPen(float z);
    int planXY(float x, float y, bool rapid, float feed);
    bool sendMove(float x, float y, uint32_t ms);
    bool sendPen(float z, bool queued);
    bool sendDwell(uint32_t ms);
    int servoFor(float z) const;
    void ebbFailed();
};
} // namespace tl
