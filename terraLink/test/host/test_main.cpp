// Host tests for the terraLink core. Build and run with test/host/run.sh.
#include "../../lib/core/machine.h"
#include "fake_ebb.h"
#include <functional>

static int failures = 0, checks = 0;
#define CHECK(cond, ...) \
    do { checks++; if (!(cond)) { failures++; printf("  FAIL %s:%d  %s  -- ", __FILE__, __LINE__, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Rig
{
    FakeHal hal;
    tl::Config cfg;
    tl::Machine m;
    Rig() : m(hal, cfg) { m.clientOpened(0); }

    void boot() { spin(100); settle(); }
    void spin(double ms)
    {
        double end = hal.now + ms;
        while (hal.now < end) if (!m.step()) hal.sleepMs(1);
    }
    std::string state()
    {
        char r[600];
        m.report(r, sizeof(r));
        return std::string(r + 1, strcspn(r + 1, "|>"));
    }
    std::string reportLine()
    {
        char r[600];
        m.report(r, sizeof(r));
        return r;
    }
    // Runs until Idle (or the limit). Returns how long it took.
    double settle(double limitMs = 600000)
    {
        double t0 = hal.now;
        spin(30);
        while (state() != "Idle" && hal.now - t0 < limitMs) spin(5);
        return hal.now - t0;
    }
    // Sends a line the way a careful streamer would: waits for room.
    void send(const char *line)
    {
        while (!m.submitLine(0, line)) spin(2);
    }
    void xy(double &x, double &y)
    {
        double m1, m2;
        hal.position(hal.now, m1, m2);
        x = (m1 + m2) / 2 / cfg.stepsPerMm;
        y = (m1 - m2) / 2 / cfg.stepsPerMm;
    }
    // Peak speed and acceleration of the carriage over everything recorded.
    void dynamics(double &vmax, double &amax)
    {
        vmax = amax = 0;
        double pvx = 0, pvy = 0, pt = -1;
        for (auto &s : hal.segs)
        {
            double dur = (s.t1 - s.t0) / 1000.0;
            double vx = (s.m1 + s.m2) / 2.0 / cfg.stepsPerMm / dur, vy = (s.m1 - s.m2) / 2.0 / cfg.stepsPerMm / dur;
            double v = sqrt(vx * vx + vy * vy);
            if (v > vmax) vmax = v;
            if (pt >= 0 && s.t0 - pt < 1.0)
            {
                // Judged over a slice either side: step rounding makes
                // the per-slice figure noisy.
                double a = sqrt((vx - pvx) * (vx - pvx) + (vy - pvy) * (vy - pvy)) / 0.02;
                if (a > amax) amax = a;
            }
            else { pvx = pvy = 0; }
            pvx = vx; pvy = vy; pt = s.t1;
        }
    }
};

static void testConnectAndPen()
{
    printf("connect, servo setup, pen\n");
    Rig r;
    r.boot();
    CHECK(r.state() == "Idle", "state %s", r.state().c_str());
    auto has = [&](const char *c) { for (auto &l : r.hal.log) if (l == c) return true; return false; };
    CHECK(has("SC,4,20641") && has("SC,5,15248") && has("SC,11,1618") && has("SC,12,1079") && has("SC,8,8"),
          "standard servo setup doesn't match the plotter's own software");
    CHECK(r.hal.pens.size() == 1 && r.hal.pens[0].up == 1 && r.hal.pens[0].pin == 1, "pen should be raised on connect");
    CHECK(!r.hal.motorsOn, "motors should stay off until the first move");

    r.send("G0Z0");
    r.settle();
    r.send("G0Z5");
    r.settle();
    CHECK(r.hal.pens.size() == 3 && r.hal.pens[1].up == 0 && r.hal.pens[2].up == 1, "pen down then up, got %zu events", r.hal.pens.size());
    CHECK(r.hal.count(0, "ok") == 2, "two oks, got %d", r.hal.count(0, "ok"));

    Rig b;
    b.cfg.servoType = 1;
    b.boot();
    auto hasB = [&](const char *c) { for (auto &l : b.hal.log) if (l == c) return true; return false; };
    CHECK(hasB("SC,4,9720") && hasB("SC,5,7560") && hasB("SC,11,231") && hasB("SC,12,154") && hasB("SC,8,1"), "brushless servo setup");
    CHECK(b.hal.pens.size() == 1 && b.hal.pens[0].pin == 2, "brushless servo is on pin 2");
}

static void testJog()
{
    printf("jog\n");
    Rig r;
    r.boot();
    r.m.realtime(0, 0x85);
    r.send("$J=G91 G21 X10.000 F3000");
    r.spin(60);
    CHECK(r.state() == "Jog", "state %s", r.state().c_str());
    CHECK(r.hal.motorsOn, "first move enables the motors");
    double t = r.settle();
    double x, y;
    r.xy(x, y);
    CHECK(fabs(x - 10) < 0.01 && fabs(y) < 0.01, "at %.3f,%.3f", x, y);
    CHECK(t < 600, "10mm jog took %.0f ms", t);
    r.send("$J=G91 G21 Y-5 F3000"); // off the bed: clipped
    r.settle();
    r.xy(x, y);
    CHECK(fabs(y) < 0.01, "jog past the edge should clip, y=%.3f", y);
    r.send("$J=G91 G21 X1000 F6000");
    r.settle();
    r.xy(x, y);
    CHECK(fabs(x - r.cfg.travelX) < 0.01, "clipped to travel, x=%.3f", x);
    double v, a;
    r.dynamics(v, a);
    CHECK(v <= 100.5, "jog F6000 is 100mm/s, peak %.1f", v);
    CHECK(a <= r.cfg.accelUp * 1.3, "accel %.0f over the limit %.0f", a, r.cfg.accelUp);
    CHECK(r.hal.rateErrors == 0, "EBB rejected %d moves", r.hal.rateErrors);
    CHECK(r.hal.count(0, "ok") == 3, "oks %d", r.hal.count(0, "ok"));
}

static void testJogCancel()
{
    printf("jog cancel\n");
    Rig r;
    r.boot();
    r.send("$J=G91 G21 X200 F6000");
    r.spin(700);
    r.m.realtime(0, 0x85);
    r.send("$J=G91 G21 X-1 F6000"); // the dial always sends cancel + new jog together
    r.settle();
    double x, y;
    r.xy(x, y);
    CHECK(x > 20 && x < 120, "should have stopped early, x=%.2f", x);
    char rep[300];
    r.m.report(rep, sizeof(rep));
    float mx = 0;
    sscanf(strstr(rep, "MPos:") + 5, "%f", &mx);
    CHECK(fabs(mx - x) < 0.02, "reported %.3f, actually %.3f", mx, x);
    double v, a;
    r.dynamics(v, a);
    CHECK(a <= r.cfg.accelUp * 1.5, "cancel should brake, not stop dead: %.0f", a);
}

static void testCircleStream()
{
    printf("streamed circle (as the spirograph sends)\n");
    Rig r;
    r.boot();
    double began = r.hal.now;
    r.send("G90");
    r.send("G0 X80 Y50");
    r.send("G0Z0");
    int lines = 3;
    for (int i = 1; i <= 720; i++)
    {
        char l[64];
        double a = i * M_PI / 360;
        snprintf(l, sizeof(l), "G1 X%.3f Y%.3f F6000", 50 + 30 * cos(a), 50 + 30 * sin(a));
        r.send(l);
        lines++;
    }
    r.send("G0Z5");
    lines++;
    r.settle();
    double t = r.hal.now - began;
    double x, y;
    r.xy(x, y);
    CHECK(fabs(x - 80) < 0.02 && fabs(y - 50) < 0.02, "ends where it started: %.3f,%.3f", x, y);
    CHECK(r.hal.count(0, "ok") == lines, "one ok per line: %d of %d", r.hal.count(0, "ok"), lines);
    double v, a;
    r.dynamics(v, a);
    // 188mm of circle at 60mm/s is 3.1s, plus the approach and the pen.
    CHECK(t < 6500, "circle took %.0f ms -- crawling", t);
    CHECK(v > 50 && v <= r.cfg.speedUp + 1, "peak speed %.1f", v);
    CHECK(a <= r.cfg.accelUp * 1.3, "accel %.0f", a);
    CHECK(r.hal.rateErrors == 0 && r.hal.maxRate <= 25000, "step rate %.0f", r.hal.maxRate);
    // Every point drawn lies on the circle.
    double worst = 0, m1 = 0, m2 = 0;
    bool drawing = false;
    size_t pen = 0;
    for (auto &s : r.hal.segs)
    {
        while (pen < r.hal.pens.size() && r.hal.pens[pen].t <= s.t0 + 0.5) drawing = r.hal.pens[pen++].up == 0;
        m1 += s.m1; m2 += s.m2;
        if (!drawing) continue;
        double px = (m1 + m2) / 2 / 80.0, py = (m1 - m2) / 2 / 80.0;
        double e = fabs(sqrt((px - 50) * (px - 50) + (py - 50) * (py - 50)) - 30);
        if (e > worst) worst = e;
    }
    CHECK(worst < 0.05, "strays %.3f mm from the circle", worst);
    printf("  circle: %.1fs, peak %.0f mm/s, %zu moves, worst error %.3f mm\n", t / 1000, v, r.hal.segs.size(), worst);
}

static void testCorners()
{
    printf("sharp corners are hit exactly\n");
    Rig r;
    r.boot();
    r.send("G0Z0");
    r.send("G1 X40 Y0 F3000");
    r.send("G1 X40 Y30");
    r.send("G1 X0 Y30");
    r.send("G1 X0 Y0");
    r.settle();
    bool c1 = false, c2 = false, c3 = false;
    double m1 = 0, m2 = 0;
    for (auto &s : r.hal.segs)
    {
        m1 += s.m1; m2 += s.m2;
        double x = (m1 + m2) / 2 / 80.0, y = (m1 - m2) / 2 / 80.0;
        if (fabs(x - 40) < 0.01 && fabs(y) < 0.01) c1 = true;
        if (fabs(x - 40) < 0.01 && fabs(y - 30) < 0.01) c2 = true;
        if (fabs(x) < 0.01 && fabs(y - 30) < 0.01) c3 = true;
    }
    CHECK(c1 && c2 && c3, "a corner was cut: %d %d %d", c1, c2, c3);
    double v, a;
    r.dynamics(v, a);
    CHECK(v <= 50.5, "F3000 is 50mm/s, peak %.1f", v);
    // A corner is turned at a small but non-zero speed, which this
    // slice-to-slice measure reads as a burst of acceleration.
    CHECK(a <= r.cfg.accelDown * 2.5, "accel %.0f vs %.0f", a, r.cfg.accelDown);
}

static void testHoldResume()
{
    printf("feed hold and resume\n");
    Rig r;
    r.boot();
    r.send("G0Z0");
    r.send("G1 X150 Y0 F3000");
    r.spin(1500);
    r.m.realtime(0, '!');
    r.spin(600);
    CHECK(r.state() == "Hold:0", "state %s", r.state().c_str());
    double x, y;
    r.xy(x, y);
    CHECK(x > 20 && x < 140, "held mid-line at %.2f", x);
    CHECK(r.hal.pens.back().up == 1, "pen lifts while held");
    double x2, y2;
    r.spin(500);
    r.xy(x2, y2);
    CHECK(fabs(x2 - x) < 1e-6, "moved while held");
    r.m.realtime(0, '~');
    r.settle();
    r.xy(x, y);
    CHECK(fabs(x - 150) < 0.01, "finished at %.3f", x);
    int downs = 0;
    for (auto &p : r.hal.pens) if (!p.up) downs++;
    CHECK(downs == 2, "pen goes back down on resume (%d)", downs);
}

static void testJob()
{
    printf("stored job\n");
    Rig r;
    std::string g = "; a square\nG21 G90\nG0 X10 Y10\nM3 S1000\nG1 X60 Y10 F2400\nG1 X60 Y60\nG2 X10 Y10 I-50 J0\nM5\nG0 X0 Y0\n";
    r.hal.files["/drawings/square.gcode"] = g;
    r.boot();
    r.send("$Report/Interval=100");
    r.send("$SD/Run=drawings/square.gcode");
    r.spin(300);
    CHECK(r.state() == "Run", "state %s", r.state().c_str());
    CHECK(r.reportLine().find("|SD:") != std::string::npos && r.reportLine().find("drawings/square.gcode") != std::string::npos,
          "report %s", r.reportLine().c_str());
    r.send("G0 X5"); // refused while a file has the machine
    r.settle();
    CHECK(r.hal.count(0, "error:8") == 1, "G-code during a job should be error:8");
    CHECK(r.reportLine().find("SD:") == std::string::npos, "SD: must go once the job is over");
    double x, y;
    r.xy(x, y);
    CHECK(fabs(x) < 0.01 && fabs(y) < 0.01, "back at origin: %.3f,%.3f", x, y);
    CHECK(r.hal.countPrefix(0, "<Run") > 10, "auto-reports while running: %d", r.hal.countPrefix(0, "<Run"));
    CHECK(r.hal.pens.back().up == 1, "pen up at the end");
    CHECK(r.hal.rateErrors == 0, "rate errors");
    CHECK(r.hal.count(0, "error:60") == 0, "file should have opened");
    r.send("$SD/Run=nope.gcode");
    r.spin(50);
    CHECK(r.hal.count(0, "error:60") == 1, "missing file is error:60");
}

static void testResetMidMove()
{
    printf("stop (hold + soft reset) mid-job\n");
    Rig r;
    r.hal.files["/long.gcode"] = "G0Z0\nG1 X200 Y100 F6000\nG1 X0 Y0\n";
    r.boot();
    r.send("$SD/Run=long.gcode");
    r.spin(1200);
    r.m.realtime(0, '!');
    r.m.realtime(0, 0x18);
    r.spin(400);
    CHECK(r.state() == "Idle", "state %s", r.state().c_str());
    double x, y, x2, y2;
    r.xy(x, y);
    r.spin(500);
    r.xy(x2, y2);
    CHECK(fabs(x - x2) < 1e-6 && x > 1, "should be stopped part-way, x=%.2f", x);
    char rep[300];
    r.m.report(rep, sizeof(rep));
    float mx = 0, my = 0;
    sscanf(strstr(rep, "MPos:") + 5, "%f,%f", &mx, &my);
    CHECK(fabs(mx - x) < 0.02 && fabs(my - y) < 0.02, "position kept: says %.2f,%.2f is %.2f,%.2f", mx, my, x, y);
    CHECK(r.hal.pens.back().up == 1, "pen up after a stop");
    r.send("$H");
    r.settle();
    r.xy(x, y);
    CHECK(fabs(x) < 0.01 && fabs(y) < 0.01, "$H returns home: %.3f,%.3f", x, y);
}

static void testZeroAndOffsets()
{
    printf("set zero, work offsets, park\n");
    Rig r;
    r.boot();
    r.send("$J=G91 G21 X50 F6000");
    r.send("$J=G91 G21 Y40 F6000");
    r.settle();
    r.send("G10 L20 P0 X0");
    r.send("G10 L20 P0 Y0");
    r.spin(20);
    CHECK(r.reportLine().find("WCO:50.000,40.000,0.000") != std::string::npos, "%s", r.reportLine().c_str());
    r.send("G90");
    r.send("G0 X10 Y10");
    r.settle();
    double x, y;
    r.xy(x, y);
    CHECK(fabs(x - 60) < 0.01 && fabs(y - 50) < 0.01, "work coords: %.2f,%.2f", x, y);
    r.send("G90 G53 G0 Y420.000 F6000"); // the dial's park move, sized for a terraPen
    r.settle();
    r.xy(x, y);
    CHECK(fabs(y - r.cfg.travelY) < 0.01 && fabs(x - 60) < 0.01, "park clips to this plotter: %.2f,%.2f", x, y);
}

static void testUnplugAndPower()
{
    printf("unplugged, and no motor power\n");
    Rig r;
    r.boot();
    r.send("$J=G91 G21 X100 F6000");
    r.spin(400);
    r.hal.plugged = false;
    r.boot();
    CHECK(r.state() == "Alarm", "state %s", r.state().c_str());
    r.send("G0 X5");
    r.spin(20);
    CHECK(r.hal.count(0, "error:9") == 1, "motion while alarmed is error:9");
    r.hal.plugged = true;
    r.hal.rx.clear();
    r.spin(200);
    CHECK(r.state() == "Idle", "recovers when plugged back in: %s", r.state().c_str());

    Rig p;
    p.hal.powered = false;
    p.boot();
    p.send("$H");
    p.spin(50);
    CHECK(p.state() == "Alarm" && p.hal.count(0, "error:9") == 1, "no motor power: %s", p.state().c_str());
    bool said = false;
    for (auto &l : p.hal.broadcast) if (l.find("no motor power") != std::string::npos) said = true;
    CHECK(said, "should say why");
    p.hal.powered = true;
    p.send("$X");
    p.spin(50);
    CHECK(p.state() == "Idle", "$X clears it once power is back: %s", p.state().c_str());
}

static void testHomeWhenAlreadyHome()
{
    printf("$H at home still shows Home (terraDial waits to see it)\n");
    Rig r;
    r.boot();
    r.send("$Report/Interval=100");
    r.send("$H");
    r.spin(1000);
    CHECK(r.hal.countPrefix(0, "<Home") >= 2, "Home reports seen: %d", r.hal.countPrefix(0, "<Home"));
    CHECK(r.state() == "Idle", "then Idle: %s", r.state().c_str());
    CHECK(r.hal.count(0, "ok") == 2, "oks %d", r.hal.count(0, "ok"));
}

static void testFlipY()
{
    printf("flipped Y (origin bottom-left)\n");
    Rig r;
    r.cfg.flipY = true;
    r.boot();
    r.send("$H");
    r.settle();
    CHECK(r.reportLine().find("MPos:0.000,218.000") != std::string::npos, "%s", r.reportLine().c_str());
    r.send("G90");
    r.send("G0 X20 Y200");
    r.settle();
    double x, y;
    r.xy(x, y);
    CHECK(fabs(x - 20) < 0.01 && fabs(y - 18) < 0.01, "physical %.2f,%.2f", x, y);
}

static void testLongPlot()
{
    printf("long plot of tiny segments: no drift, no stalls\n");
    Rig r;
    std::string g = "G90\n";
    unsigned seed = 7;
    double x = 100, y = 100;
    char l[64];
    int strokes = 0;
    for (int s = 0; s < 150; s++)
    {
        seed = seed * 1103515245u + 12345u;
        x = 20 + (seed >> 8) % 250; seed = seed * 1103515245u + 12345u;
        y = 20 + (seed >> 8) % 170;
        snprintf(l, sizeof(l), "G0 X%.2f Y%.2f\nG1 Z0\n", x, y); g += l;
        double dir = (seed >> 4) % 628 / 100.0;
        for (int i = 0; i < 120; i++)
        {
            seed = seed * 1103515245u + 12345u;
            dir += ((int)((seed >> 8) % 200) - 100) / 400.0;
            x += 0.3 * cos(dir); y += 0.3 * sin(dir);
            snprintf(l, sizeof(l), "G1 X%.3f Y%.3f F3000\n", x, y); g += l;
        }
        g += "G0 Z5\n";
        strokes++;
    }
    g += "G0 X0 Y0\n";
    r.hal.files["/scribble.gcode"] = g;
    r.boot();
    r.send("$SD/Run=scribble.gcode");
    double t = r.settle(3600000);
    double fx, fy;
    r.xy(fx, fy);
    CHECK(fabs(fx) < 1e-9 && fabs(fy) < 1e-9, "drifted: %.4f,%.4f", fx, fy);
    int downs = 0;
    for (auto &p : r.hal.pens) if (!p.up) downs++;
    CHECK(downs == strokes, "%d pen-downs for %d strokes", downs, strokes);
    CHECK(r.hal.rateErrors == 0, "rate errors %d", r.hal.rateErrors);
    double v, a;
    r.dynamics(v, a);
    CHECK(a <= r.cfg.accelUp * 1.5, "accel %.0f", a);
    printf("  %d strokes, %.0f s, %zu moves, peak %.0f mm/s, peak accel %.0f mm/s2\n", strokes, t / 1000, r.hal.segs.size(), v, a);
}

int main()
{
    testConnectAndPen();
    testJog();
    testJogCancel();
    testCircleStream();
    testCorners();
    testHoldResume();
    testJob();
    testResetMidMove();
    testZeroAndOffsets();
    testUnplugAndPower();
    testHomeWhenAlreadyHome();
    testFlipY();
    testLongPlot();
    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
