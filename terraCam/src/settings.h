#pragma once
#include <Arduino.h>

// Everything the setup page can change, kept in NVS.
struct Settings
{
    char ssid[33] = "";
    char pass[65] = "";
    char host[32] = "terracam"; // http://<host>.local
    char frameSize[8] = "SVGA";  // see kFrameSizes in main.cpp
    uint8_t quality = 12;        // JPEG quality, 4 (best) .. 40 (smallest)
    uint8_t maxFps = 10;         // stream frame cap
    bool hmirror = false;
    bool vflip = true;           // the OV3660 sits upside down on this board
    bool irOnBoot = false;

    // Timelapse: follow this FluidNC plotter and record each job it runs.
    char fluidncHost[64] = "terrapen.local"; // host[:port]
    bool follow = true;
    uint16_t tlInterval = 5; // seconds between timelapse frames

    void load();
    void save();
    String toJson() const;
};

extern Settings settings;
