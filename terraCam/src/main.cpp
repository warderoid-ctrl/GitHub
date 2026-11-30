// terraCam -- a plot-watching camera on the DFRobot ESP32-S3 AI Camera.
//
//   camera.cpp         the camera and the shared newest frame
//   web.cpp            the web servers (live view on :81, everything else on :80)
//   timelapse.cpp      timelapses on the microSD card
//   fluidnc_watch.cpp  follows the plotter and records each job

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#include "camera.h"
#include "settings.h"
#include "timelapse.h"
#include "fluidnc_watch.h"
#include "web.h"

const char *TERRACAM_VERSION = "0.2.0";
bool apMode = false;

static void startWifi()
{
    WiFi.persistent(false);
    WiFi.setHostname(settings.host);
    if (settings.ssid[0])
    {
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false); // smoother video
        WiFi.begin(settings.ssid, settings.pass);
        Serial.printf("[wifi] joining %s", settings.ssid);
        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 20000)
        {
            delay(250);
            Serial.print('.');
        }
        Serial.println();
    }
    if (WiFi.status() != WL_CONNECTED)
    {
        apMode = true;
        char name[24];
        snprintf(name, sizeof name, "terraCam-%04X", (uint16_t)(ESP.getEfuseMac() >> 32));
        WiFi.mode(WIFI_AP);
        WiFi.softAP(name);
        Serial.printf("[wifi] hotspot %s, setup at http://%s/\n", name, WiFi.softAPIP().toString().c_str());
    }
    else
    {
        Serial.printf("[wifi] http://%s.local/  (%s)\n", settings.host, WiFi.localIP().toString().c_str());
        // UK time, for the dates on timelapses.
        configTzTime("GMT0BST,M3.5.0/1,M10.5.0", "pool.ntp.org", "time.google.com");
    }

    if (MDNS.begin(settings.host))
    {
        MDNS.addService("http", "tcp", 80);
        MDNS.addService("terracam", "tcp", 81);
        MDNS.addServiceTxt("terracam", "tcp", "path", "/stream");
    }
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.printf("\nterraCam %s\n", TERRACAM_VERSION);

    settings.load();
    if (!psramFound()) Serial.println("[cam] no PSRAM found: check the board settings");
    cameraBegin();
    sdBegin();

    startWifi();
    webBegin();
    setIr(settings.irOnBoot);
    timelapseBegin();
    fluidncWatchBegin();
}

void loop()
{
    static uint32_t lastTry = 0;
    if (!apMode && WiFi.status() != WL_CONNECTED && millis() - lastTry > 10000)
    {
        lastTry = millis();
        WiFi.reconnect();
    }
    delay(100);
}
