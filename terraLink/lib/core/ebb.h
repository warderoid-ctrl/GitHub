#pragma once
#include "tl_hal.h"

namespace tl
{
// Talks to an EiBotBoard in its legacy reply syntax, which firmware 2.x and
// 3.x both speak: most commands answer "OK\r\n", a few queries answer one
// data line with no OK, errors start with '!'.
class Ebb
{
public:
    explicit Ebb(Hal &hal) : hal_(hal) {}

    enum Reply
    {
        OK,       // "OK", optionally preceded by a data line (QS, QC, ES)
        DATA_ONLY // one line, no OK (V, QG)
    };

    // Sends `text` and waits for its reply. `data` receives the data line,
    // if the command has one. False on timeout, write failure or '!' error.
    bool cmd(const char *text, Reply reply = OK, char *data = nullptr, size_t dataMax = 0,
             uint32_t timeoutMs = 1500);

    const char *lastError() const { return err_; }
    void resetInput() { len_ = pos_ = 0; }

private:
    Hal &hal_;
    char buf_[96];
    size_t len_ = 0, pos_ = 0;
    char err_[64] = "";

    bool readLine(char *out, size_t max, uint32_t timeoutMs);
};
} // namespace tl
