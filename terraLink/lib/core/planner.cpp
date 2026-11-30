#include "planner.h"
#include <math.h>

namespace tl
{
namespace
{
    // Slower than this isn't worth ramping through: start and finish here.
    const float V_START = 5.0f; // mm/s
    const float FINISH_MM = 0.02f;
    const float SHARP_COS = 0.95f; // ~18 degrees
}

void Planner::configure(float corneringMm, uint16_t sliceMs)
{
    cornering_ = corneringMm > 0.001f ? corneringMm : 0.001f;
    dt_ = (sliceMs < 5 ? 5 : sliceMs) / 1000.0f;
}

void Planner::reset(float x, float y)
{
    head_ = count_ = 0;
    done_ = 0;
    v_ = 0;
    cx_ = px_ = x;
    cy_ = py_ = y;
    stopping_ = stopped_ = false;
}

Planner::Item *Planner::push()
{
    if (count_ >= CAP) return nullptr;
    Item *it = &at(count_);
    count_++;
    return it;
}

void Planner::pop()
{
    head_ = (head_ + 1) % CAP;
    count_--;
    done_ = 0;
}

bool Planner::addLine(float x, float y, float speed, float accel)
{
    float dx = x - px_, dy = y - py_;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f) return true;
    if (count_ >= CAP) return false;

    float ux = dx / len, uy = dy / len;
    float vEntry = 0;
    bool sharp = true;
    if (count_ > 0 && at(count_ - 1).kind == Slice::MOVE)
    {
        const Item &prev = at(count_ - 1);
        float dot = prev.ux * ux + prev.uy * uy; // cos of the change of direction
        float a = accel < prev.accel ? accel : prev.accel;
        float v2;
        if (dot > 0.99999f) v2 = 1e12f;
        else if (dot < -0.9999f) v2 = 0;
        else
        {
            // Junction deviation (as GRBL): the speed at which an arc that
            // strays `cornering_` from the corner can be followed.
            float sinHalf = sqrtf(0.5f * (1.0f + dot));
            v2 = a * cornering_ * sinHalf / (1.0f - sinHalf);
            // That alone lets a curve drawn as many tiny segments be taken
            // at any speed, each corner being nearly straight. So also
            // limit by the curve's radius, taken from this corner.
            float shorter = len < prev.len ? len : prev.len;
            float r = shorter / acosf(dot);
            if (a * r < v2) v2 = a * r;
        }
        vEntry = sqrtf(v2);
        if (prev.vnom < vEntry) vEntry = prev.vnom;
        if (speed < vEntry) vEntry = speed;
        sharp = dot < SHARP_COS;
    }

    Item *it = push();
    it->kind = Slice::MOVE;
    it->sharp = sharp;
    it->x = x;
    it->y = y;
    it->ux = ux;
    it->uy = uy;
    it->len = len;
    it->vnom = speed > 0.1f ? speed : 0.1f;
    it->accel = accel > 1.0f ? accel : 1.0f;
    it->vEntry = vEntry;
    px_ = x;
    py_ = y;
    return true;
}

bool Planner::addPen(float z)
{
    Item *it = push();
    if (!it) return false;
    it->kind = Slice::PEN;
    it->z = z;
    return true;
}

bool Planner::addDwell(uint32_t ms)
{
    Item *it = push();
    if (!it) return false;
    it->kind = Slice::DWELL;
    it->ms = ms;
    return true;
}

bool Planner::addMotorsOff()
{
    Item *it = push();
    if (!it) return false;
    it->kind = Slice::MOTORS_OFF;
    return true;
}

// The fastest the next slice may go and still be able to brake for every
// limit ahead. For a limit `lim` at distance d, travelling v for one slice
// and then braking at a must fit: v^2 <= lim^2 + 2a(d - v*dt).
float Planner::speedCap()
{
    const Item &h = at(0);
    float a = h.accel;
    float cap = h.vnom;
    float d = h.len - done_;
    float reach = h.vnom + a * dt_;
    reach = reach * reach / (2.0f * a); // beyond this no limit can bind
    for (int i = 1;; i++)
    {
        bool line = i < count_ && at(i).kind == Slice::MOVE;
        float lim = line ? at(i).vEntry : 0.0f;
        float allowed = -a * dt_ + sqrtf(a * a * dt_ * dt_ + lim * lim + 2.0f * a * d);
        if (allowed < cap) cap = allowed;
        if (!line || d > reach) break;
        d += at(i).len;
    }
    return cap;
}

bool Planner::next(Slice &out)
{
    if (count_ == 0)
    {
        v_ = 0;
        if (stopping_) stopped_ = true;
        return false;
    }
    if (stopping_ && v_ <= 0)
    {
        stopped_ = true;
        return false;
    }

    Item &h = at(0);
    if (h.kind != Slice::MOVE)
    {
        out.kind = (Slice::Kind)h.kind;
        out.z = h.z;
        out.ms = h.ms;
        out.x = cx_;
        out.y = cy_;
        pop();
        v_ = 0;
        return true;
    }

    float a = h.accel;
    float vn = v_ + a * dt_;
    float cap = speedCap();
    if (vn > cap) vn = cap;
    if (stopping_)
    {
        float braked = v_ - a * dt_;
        if (braked < vn) vn = braked;
        if (vn < V_START)
        {
            v_ = 0;
            stopped_ = true;
            return false;
        }
    }
    else
    {
        float floor = h.vnom < V_START ? h.vnom : V_START;
        if (vn < floor) vn = floor;
    }

    // Travel vn*dt along the path. Gentle corners are cut straight across
    // (at these speeds the error is a few hundredths of a mm); a sharp one
    // ends the slice early, so the corner itself is hit exactly.
    float want = vn * dt_, moved = 0;
    while (count_ > 0)
    {
        Item &c = at(0);
        float rem = c.len - done_;
        if (want - moved < rem - FINISH_MM)
        {
            done_ += want - moved;
            moved = want;
            float left = c.len - done_;
            cx_ = c.x - c.ux * left;
            cy_ = c.y - c.uy * left;
            break;
        }
        moved += rem;
        cx_ = c.x;
        cy_ = c.y;
        pop();
        if (count_ == 0 || at(0).kind != Slice::MOVE)
        {
            vn = 0; // the limit there was zero, and we've arrived
            break;
        }
        if (at(0).sharp || moved >= want) break;
    }

    float ms = dt_ * 1000.0f * (want > 0 ? moved / want : 1.0f);
    out.kind = Slice::MOVE;
    out.x = cx_;
    out.y = cy_;
    out.z = 0;
    out.ms = ms < 1.0f ? 1u : (uint32_t)lroundf(ms);
    // The speed just travelled at -- except on arriving at a full stop.
    v_ = vn;
    if (count_ == 0) v_ = 0;
    return true;
}
} // namespace tl
