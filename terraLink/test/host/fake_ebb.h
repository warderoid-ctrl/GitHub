#pragma once
// A pretend EiBotBoard and a pretend clock, for testing the core on a
// desktop. Time is virtual: it only moves when the code under test sleeps
// or waits, or when the "EBB" makes it wait for room in its queue -- so a
// ten-minute plot tests in milliseconds, and every run is identical.
#include "../../lib/core/tl_hal.h"
#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

struct FakeHal : tl::Hal
{
    // ---- clock ----
    double now = 1000;
    uint32_t millis() override { return (uint32_t)now; }
    void sleepMs(uint32_t ms) override { now += ms; }

    // ---- the EBB ----
    bool plugged = true;
    bool powered = true;
    std::string rx; // bytes waiting to be read by the host
    std::string partial;
    std::vector<std::string> log; // every command received

    struct Seg { double t0, t1; long m1, m2; };
    std::vector<Seg> segs;      // motor moves, in order
    std::vector<double> queued; // end times of everything in the motion queue
    double queueEnd = 0;
    long base1 = 0, base2 = 0; // step counters at the last reset of `segs`
    struct PenEvent { double t; int up; int pin; };
    std::vector<PenEvent> pens;
    bool motorsOn = false;
    double maxRate = 0; // steps/s, worst seen on either motor
    int rateErrors = 0;

    bool ebbPresent() override { return plugged; }
    int ebbRead(char *buf, size_t max, uint32_t timeoutMs) override
    {
        if (rx.empty())
        {
            now += timeoutMs;
            return 0;
        }
        size_t n = rx.size() < max ? rx.size() : max;
        memcpy(buf, rx.data(), n);
        rx.erase(0, n);
        return (int)n;
    }
    bool ebbWrite(const char *data, size_t len) override
    {
        if (!plugged) return false;
        now += 0.3; // a USB round trip
        for (size_t i = 0; i < len; i++)
        {
            if (data[i] == '\r' || data[i] == '\n')
            {
                if (!partial.empty()) command(partial);
                partial.clear();
            }
            else partial += data[i];
        }
        return true;
    }

    // One command executing plus one waiting; a third blocks until there
    // is room, which is how the real board paces its sender.
    void enqueue(double dur)
    {
        while (!queued.empty() && queued.front() <= now) queued.erase(queued.begin());
        if (queued.size() >= 2)
        {
            now = queued.front();
            queued.erase(queued.begin());
        }
        double start = queueEnd > now ? queueEnd : now;
        queueEnd = start + dur;
        queued.push_back(queueEnd);
    }

    void position(double t, double &m1, double &m2)
    {
        m1 = base1;
        m2 = base2;
        for (auto &s : segs)
        {
            if (t >= s.t1) { m1 += s.m1; m2 += s.m2; }
            else if (t > s.t0)
            {
                double f = (t - s.t0) / (s.t1 - s.t0);
                m1 += s.m1 * f;
                m2 += s.m2 * f;
            }
        }
    }

    void command(const std::string &c)
    {
        log.push_back(c);
        std::vector<long> a;
        std::string name = c.substr(0, c.find(','));
        for (size_t p = c.find(','); p != std::string::npos; p = c.find(',', p + 1)) a.push_back(atol(c.c_str() + p + 1));

        if (name == "V") { rx += "EBBv13_and_above EB Firmware Version 3.0.2\r\n"; return; }
        if (name == "QC") { rx += powered ? "0394,0300\r\nOK\r\n" : "0394,0012\r\nOK\r\n"; return; }
        if (name == "QS")
        {
            double m1, m2;
            position(now, m1, m2);
            char b[64];
            snprintf(b, sizeof(b), "%ld,%ld\n\rOK\r\n", lround(m1), lround(m2));
            rx += b;
            return;
        }
        if (name == "ES")
        {
            double m1, m2;
            position(now, m1, m2);
            base1 = lround(m1);
            base2 = lround(m2);
            segs.clear();
            queued.clear();
            queueEnd = now;
            rx += "1\n\rOK\r\n";
            return;
        }
        if (name == "EM")
        {
            enqueue(0);
            motorsOn = a.size() && a[0] != 0;
            base1 = base2 = 0;
            segs.clear();
            rx += "OK\r\n";
            return;
        }
        if (name == "XM" || name == "SM")
        {
            if (a.size() < 3 || a[0] < 1) { rx += "!0 Err: bad parameters\r\n"; return; }
            long m1 = name == "XM" ? a[1] + a[2] : a[1];
            long m2 = name == "XM" ? a[1] - a[2] : a[2];
            double r = (labs(m1) > labs(m2) ? labs(m1) : labs(m2)) * 1000.0 / a[0];
            if (r > maxRate) maxRate = r;
            if (r > 25000) { rateErrors++; rx += "!0 Err: step rate too high\r\n"; return; }
            enqueue((double)a[0]);
            if (m1 || m2) segs.push_back({queueEnd - a[0], queueEnd, m1, m2});
            rx += "OK\r\n";
            return;
        }
        if (name == "SP")
        {
            enqueue(a.size() > 1 ? (double)a[1] : 0);
            pens.push_back({queueEnd, (int)a[0], a.size() > 2 ? (int)a[2] : 1});
            rx += "OK\r\n";
            return;
        }
        if (name == "S2")
        {
            enqueue(a.size() > 3 ? (double)a[3] : 0);
            rx += "OK\r\n";
            return;
        }
        if (name == "SC" || name == "SR" || name == "CS" || name == "CU") { rx += "OK\r\n"; return; }
        rx += "!8 Err: Unknown command\r\n";
    }

    // ---- stored jobs ----
    std::map<std::string, std::string> files;
    std::string open;
    size_t pos = 0;
    bool jobOpen(const char *path, uint32_t &size) override
    {
        auto it = files.find(path);
        if (it == files.end()) return false;
        open = it->second;
        pos = 0;
        size = (uint32_t)open.size();
        return true;
    }
    int jobReadLine(char *buf, size_t max) override
    {
        if (pos >= open.size()) return -1;
        size_t e = open.find('\n', pos);
        if (e == std::string::npos) e = open.size();
        size_t n = e - pos < max - 1 ? e - pos : max - 1;
        memcpy(buf, open.data() + pos, n);
        buf[n] = 0;
        pos = e + 1;
        return (int)n;
    }
    uint32_t jobPos() override { return (uint32_t)(pos < open.size() ? pos : open.size()); }
    void jobClose() override {}
    bool fileDelete(const char *path) override { return files.erase(path) > 0; }

    // ---- clients ----
    std::vector<std::string> out[8];
    std::vector<std::string> broadcast;
    void emit(int client, const char *line) override
    {
        if (client < 0) broadcast.push_back(line);
        else out[client].push_back(line);
    }
    void lock() override {}
    void unlock() override {}

    int count(int client, const char *what)
    {
        int n = 0;
        for (auto &l : out[client]) if (l == what) n++;
        return n;
    }
    int countPrefix(int client, const char *what)
    {
        int n = 0;
        for (auto &l : out[client]) if (!l.compare(0, strlen(what), what)) n++;
        return n;
    }
};
