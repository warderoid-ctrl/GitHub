#pragma once
// terraLink core -- platform interface.
//
// Everything in lib/core is plain C++ with no Arduino or ESP-IDF includes,
// so the whole machine (G-code, planner, FluidNC emulation, EBB driver) can
// be built and tested on a desktop against a simulated EBB (test/host).
// The firmware supplies one Hal; the tests supply another.
#include <stddef.h>
#include <stdint.h>

namespace tl
{
struct Hal
{
    virtual ~Hal() {}
    virtual uint32_t millis() = 0;
    virtual void sleepMs(uint32_t ms) = 0;

    // The EBB's USB serial port.
    virtual bool ebbPresent() = 0;
    virtual bool ebbWrite(const char *data, size_t len) = 0;
    // Up to `max` bytes; returns 0 if nothing arrived within timeoutMs.
    virtual int ebbRead(char *buf, size_t max, uint32_t timeoutMs) = 0;

    // Stored jobs. Paths start with '/'.
    virtual bool jobOpen(const char *path, uint32_t &size) = 0;
    virtual int jobReadLine(char *buf, size_t max) = 0; // line length, or -1 at end of file
    virtual uint32_t jobPos() = 0;                      // bytes read so far
    virtual void jobClose() = 0;
    virtual bool fileDelete(const char *path) = 0;

    // A line for one client (>= 0) or for every connected client (< 0).
    virtual void emit(int client, const char *line) = 0;

    // Guards the inbox, which the network side fills and step() drains.
    virtual void lock() = 0;
    virtual void unlock() = 0;
};

struct Config
{
    // Motion. AxiDraw and NextDraw: 2032 steps per inch at 1/16 microstepping.
    float stepsPerMm = 80.0f;
    float travelX = 300.0f; // mm
    float travelY = 218.0f;
    // G-code Y runs away from the user (origin bottom-left) rather than
    // toward them (the plotter's own top-left origin).
    bool flipY = false;

    float speedDown = 60.0f;  // mm/s, pen down
    float speedUp = 180.0f;   // mm/s, pen up
    float accelDown = 800.0f; // mm/s^2
    float accelUp = 1500.0f;
    float cornering = 0.05f; // mm, junction deviation
    uint16_t sliceMs = 20;

    // Pen lift. 0 = standard servo (pin B1), 1 = narrow-band brushless (B2).
    uint8_t servoType = 0;
    float penUpPct = 60.0f;
    float penDownPct = 30.0f;
    float penRateUpPct = 75.0f;
    float penRateDownPct = 50.0f;
    uint16_t penSettleMs = 40;
    // The G-code Z that means "fully up". Z <= 0 is fully down.
    float penUpZ = 5.0f;
};
} // namespace tl
