#pragma once
#include <stdint.h>

namespace tl
{
// One thing for the plotter to do next.
struct Slice
{
    enum Kind { MOVE, PEN, DWELL, MOTORS_OFF } kind;
    float x, y;  // MOVE: where to be at the end of it (machine mm)
    float z;     // PEN
    uint32_t ms; // MOVE, DWELL
};

// A queue of straight lines, pen moves and pauses, and the speed profile
// along it.
//
// The EBB has no planner of its own: it takes "these steps over this many
// milliseconds" and runs each at constant speed. So acceleration is made
// here, by cutting the path into short slices (20 ms by default) each a
// little faster or slower than the last.
//
// The speed for each slice is worked out as it is cut, by looking down the
// queue: at every corner ahead (and at the end of the queue, and at every
// pen move, where the speed must be zero) there is a speed limit, and the
// speed now may not be more than can be braked from in the distance left
// before it. That is the whole lookahead -- nothing is stored per block
// except its own entry limit, so lines can be added at any time.
class Planner
{
public:
    static const int CAP = 512;

    void configure(float corneringMm, uint16_t sliceMs);
    // Empties the queue and declares the machine to be at (x, y), stopped.
    void reset(float x, float y);

    int freeSlots() const { return CAP - count_; }
    bool empty() const { return count_ == 0; }

    bool addLine(float x, float y, float speed, float accel);
    bool addPen(float z);
    bool addDwell(uint32_t ms);
    bool addMotorsOff();

    // The next slice, or false if there is nothing to do (queue empty, or
    // brought to a stop by requestStop()).
    bool next(Slice &out);

    // Decelerate to a stop where we are, mid-line if need be. stopped()
    // turns true once at rest; resume() carries on from there.
    void requestStop() { stopping_ = true; }
    bool stopping() const { return stopping_; }
    bool stopped() const { return stopped_; }
    void resume() { stopping_ = stopped_ = false; }

    float x() const { return cx_; }
    float y() const { return cy_; }
    float speed() const { return v_; }
    // Where the last queued line ends: the start of the next one.
    float planX() const { return px_; }
    float planY() const { return py_; }

private:
    struct Item
    {
        uint8_t kind; // Slice::Kind
        bool sharp;   // corner into this line too tight to cut across
        float x, y, ux, uy, len;
        float vnom, accel, vEntry;
        float z;
        uint32_t ms;
    };
    Item q_[CAP];
    int head_ = 0, count_ = 0;
    float done_ = 0; // mm of the head line already travelled
    float v_ = 0;
    float cx_ = 0, cy_ = 0, px_ = 0, py_ = 0;
    float cornering_ = 0.05f;
    float dt_ = 0.02f;
    bool stopping_ = false, stopped_ = false;

    Item &at(int i) { return q_[(head_ + i) % CAP]; }
    Item *push();
    void pop();
    float speedCap();
};
} // namespace tl
