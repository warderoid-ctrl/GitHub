#include "settings.h"
#include <Preferences.h>

Settings settings;

static const char *NS = "terracam";

static void getStr(Preferences &p, const char *key, char *out, size_t len)
{
    if (!p.isKey(key)) return;
    String v = p.getString(key, "");
    strlcpy(out, v.c_str(), len);
}

void Settings::load()
{
    Preferences p;
    if (!p.begin(NS, true)) return; // nothing saved yet: keep the defaults
    getStr(p, "ssid", ssid, sizeof ssid);
    getStr(p, "pass", pass, sizeof pass);
    getStr(p, "host", host, sizeof host);
    getStr(p, "frame", frameSize, sizeof frameSize);
    quality = p.getUChar("quality", quality);
    maxFps = p.getUChar("fps", maxFps);
    hmirror = p.getBool("hmirror", hmirror);
    vflip = p.getBool("vflip", vflip);
    irOnBoot = p.getBool("irboot", irOnBoot);
    getStr(p, "fnc", fluidncHost, sizeof fluidncHost);
    follow = p.getBool("follow", follow);
    tlInterval = p.getUShort("tlint", tlInterval);
    p.end();
}

void Settings::save()
{
    Preferences p;
    p.begin(NS, false);
    p.putString("ssid", ssid);
    p.putString("pass", pass);
    p.putString("host", host);
    p.putString("frame", frameSize);
    p.putUChar("quality", quality);
    p.putUChar("fps", maxFps);
    p.putBool("hmirror", hmirror);
    p.putBool("vflip", vflip);
    p.putBool("irboot", irOnBoot);
    p.putString("fnc", fluidncHost);
    p.putBool("follow", follow);
    p.putUShort("tlint", tlInterval);
    p.end();
}

static String jsonEscape(const char *s)
{
    String out;
    for (; *s; ++s)
    {
        if (*s == '"' || *s == '\\') out += '\\';
        if ((uint8_t)*s < 0x20) continue;
        out += *s;
    }
    return out;
}

// The Wi-Fi password is never sent back out.
String Settings::toJson() const
{
    char buf[480];
    snprintf(buf, sizeof buf,
             "{\"ssid\":\"%s\",\"hasPass\":%s,\"host\":\"%s\",\"frameSize\":\"%s\","
             "\"quality\":%u,\"maxFps\":%u,\"hmirror\":%s,\"vflip\":%s,\"irOnBoot\":%s,"
             "\"fluidncHost\":\"%s\",\"follow\":%s,\"tlInterval\":%u}",
             jsonEscape(ssid).c_str(), pass[0] ? "true" : "false", jsonEscape(host).c_str(), frameSize,
             quality, maxFps, hmirror ? "true" : "false", vflip ? "true" : "false",
             irOnBoot ? "true" : "false", jsonEscape(fluidncHost).c_str(), follow ? "true" : "false",
             tlInterval);
    return String(buf);
}
