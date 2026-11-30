#include "settings.h"
#include <Preferences.h>

Settings settings;

namespace
{
    const char *NS = "terralink";
    void copy(char *dst, size_t n, const String &s)
    {
        strncpy(dst, s.c_str(), n - 1);
        dst[n - 1] = '\0';
    }
}

void Settings::load()
{
    Preferences p;
    p.begin(NS, true);
    copy(ssid, sizeof(ssid), p.getString("ssid", ""));
    copy(pass, sizeof(pass), p.getString("pass", ""));
    copy(host, sizeof(host), p.getString("host", "terralink"));
    copy(model, sizeof(model), p.getString("model", "axidraw-v3"));
    tl::Config d;
    machine.stepsPerMm = p.getFloat("spm", d.stepsPerMm);
    machine.travelX = p.getFloat("tx", d.travelX);
    machine.travelY = p.getFloat("ty", d.travelY);
    machine.flipY = p.getBool("flipy", d.flipY);
    machine.speedDown = p.getFloat("vdown", d.speedDown);
    machine.speedUp = p.getFloat("vup", d.speedUp);
    machine.accelDown = p.getFloat("adown", d.accelDown);
    machine.accelUp = p.getFloat("aup", d.accelUp);
    machine.cornering = p.getFloat("corner", d.cornering);
    machine.servoType = p.getUChar("servo", d.servoType);
    machine.penUpPct = p.getFloat("penup", d.penUpPct);
    machine.penDownPct = p.getFloat("pendown", d.penDownPct);
    machine.penRateUpPct = p.getFloat("rateup", d.penRateUpPct);
    machine.penRateDownPct = p.getFloat("ratedown", d.penRateDownPct);
    machine.penSettleMs = p.getUShort("settle", d.penSettleMs);
    machine.penUpZ = p.getFloat("penz", d.penUpZ);
    p.end();
}

void Settings::save()
{
    Preferences p;
    p.begin(NS, false);
    p.putString("ssid", ssid);
    p.putString("pass", pass);
    p.putString("host", host);
    p.putString("model", model);
    p.putFloat("spm", machine.stepsPerMm);
    p.putFloat("tx", machine.travelX);
    p.putFloat("ty", machine.travelY);
    p.putBool("flipy", machine.flipY);
    p.putFloat("vdown", machine.speedDown);
    p.putFloat("vup", machine.speedUp);
    p.putFloat("adown", machine.accelDown);
    p.putFloat("aup", machine.accelUp);
    p.putFloat("corner", machine.cornering);
    p.putUChar("servo", machine.servoType);
    p.putFloat("penup", machine.penUpPct);
    p.putFloat("pendown", machine.penDownPct);
    p.putFloat("rateup", machine.penRateUpPct);
    p.putFloat("ratedown", machine.penRateDownPct);
    p.putUShort("settle", machine.penSettleMs);
    p.putFloat("penz", machine.penUpZ);
    p.end();
}

String Settings::toJson() const
{
    // The Wi-Fi password is never sent back out.
    char b[640];
    snprintf(b, sizeof(b),
             "{\"ssid\":\"%s\",\"host\":\"%s\",\"model\":\"%s\",\"spm\":%.3f,\"tx\":%.1f,\"ty\":%.1f,\"flipy\":%d,"
             "\"vdown\":%.0f,\"vup\":%.0f,\"adown\":%.0f,\"aup\":%.0f,\"corner\":%.3f,\"servo\":%d,"
             "\"penup\":%.0f,\"pendown\":%.0f,\"rateup\":%.0f,\"ratedown\":%.0f,\"settle\":%u,\"penz\":%.1f}",
             ssid, host, model, machine.stepsPerMm, machine.travelX, machine.travelY, machine.flipY ? 1 : 0,
             machine.speedDown, machine.speedUp, machine.accelDown, machine.accelUp, machine.cornering,
             machine.servoType, machine.penUpPct, machine.penDownPct, machine.penRateUpPct, machine.penRateDownPct,
             machine.penSettleMs, machine.penUpZ);
    return String(b);
}
