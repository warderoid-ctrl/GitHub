#include "ebb.h"
#include <stdio.h>
#include <string.h>

namespace tl
{
bool Ebb::readLine(char *out, size_t max, uint32_t timeoutMs)
{
    uint32_t start = hal_.millis();
    size_t n = 0;
    for (;;)
    {
        while (pos_ < len_)
        {
            char c = buf_[pos_++];
            if (c == '\r' || c == '\n')
            {
                if (n == 0) continue; // legacy replies mix \r\n and \n\r
                out[n] = '\0';
                return true;
            }
            if (n < max - 1) out[n++] = c;
        }
        uint32_t waited = hal_.millis() - start;
        if (waited >= timeoutMs) break;
        len_ = pos_ = 0;
        int got = hal_.ebbRead(buf_, sizeof(buf_), timeoutMs - waited);
        if (got > 0) len_ = (size_t)got;
    }
    out[n] = '\0';
    return false;
}

bool Ebb::cmd(const char *text, Reply reply, char *data, size_t dataMax, uint32_t timeoutMs)
{
    // Anything still unread belongs to an earlier command that timed out.
    char junk[32];
    while (hal_.ebbRead(junk, sizeof(junk), 0) > 0) {}
    resetInput();
    if (data && dataMax) data[0] = '\0';

    char out[80];
    int n = snprintf(out, sizeof(out), "%s\r", text);
    if (n <= 0 || n >= (int)sizeof(out) || !hal_.ebbWrite(out, (size_t)n))
    {
        snprintf(err_, sizeof(err_), "write failed: %s", text);
        return false;
    }

    char line[72];
    bool failed = false;
    for (;;)
    {
        if (!readLine(line, sizeof(line), failed ? 50 : timeoutMs))
        {
            if (!failed) snprintf(err_, sizeof(err_), "no reply: %.40s", text);
            return false;
        }
        if (line[0] == '!')
        {
            // Some firmware follows an error with OK; give it a moment so
            // that OK isn't taken for the next command's.
            snprintf(err_, sizeof(err_), "%.60s", line);
            failed = true;
            if (reply == DATA_ONLY) return false;
            continue;
        }
        if (reply == DATA_ONLY)
        {
            if (data && dataMax) snprintf(data, dataMax, "%s", line);
            return true;
        }
        if (!strcmp(line, "OK")) return !failed;
        if (data && dataMax && !data[0]) snprintf(data, dataMax, "%s", line);
    }
}
} // namespace tl
