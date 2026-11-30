#pragma once
#include <Arduino.h>

// Watches a FluidNC plotter over its WebSocket and records a timelapse of
// each job it runs from SD, whoever starts it: terraDial, terraForge or the
// web UI. Read-only: it never sends the plotter anything but status queries.

struct FluidncState
{
    bool connected = false;
    char state[12] = "";   // "Idle", "Run", "Hold"...
    bool job = false;      // a file is running from SD
    float percent = -1;
    char file[96] = "";
};

void fluidncWatchBegin();       // starts its task
void fluidncWatchHostChanged(); // reconnect to settings.fluidncHost
FluidncState fluidncWatchState();
