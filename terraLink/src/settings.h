#pragma once
#include <Arduino.h>
#include "tl_hal.h"

// Everything the setup page can change, kept in NVS.
struct Settings
{
    char ssid[33] = "";
    char pass[65] = "";
    char host[32] = "terralink"; // http://<host>.local
    char model[24] = "axidraw-v3";
    tl::Config machine;

    void load();
    void save();
    String toJson() const;
};

extern Settings settings;
