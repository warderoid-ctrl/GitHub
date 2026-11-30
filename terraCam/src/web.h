#pragma once
#include <Arduino.h>

extern const char *TERRACAM_VERSION;
extern bool apMode;

void setIr(bool on);
bool irIsOn();

// Port 80: page, snapshot, status, settings, IR, timelapses, dial pictures.
// Port 81: MJPEG live view and timelapse downloads (long-running, so they
// get their own server and a task per viewer).
void webBegin();
