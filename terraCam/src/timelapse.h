#pragma once
#include <Arduino.h>

// Timelapses on the microSD card, one folder per recording:
//   /timelapse/0007/info.json   id, job, times, interval, frame count
//   /timelapse/0007/00001.jpg   frames, numbered from 1
//
// All card access goes through sdLock(): the recorder writes from its own
// task while web requests read.

bool sdBegin();
bool sdReady();
uint64_t sdFreeBytes();
uint64_t sdTotalBytes();
void sdLock();
void sdUnlock();

void timelapseBegin(); // starts the recorder task

// Asks the recorder to start a new timelapse, or to finish the current one
// (taking one last frame first). Both return straight away.
bool timelapseStart(const char *job, const char *trigger);
void timelapseStop(const char *reason);
// While paused (a feed hold), no frames are taken.
void timelapsePause(bool paused);

bool timelapseRecording();
String timelapseStatusJson(); // {"recording":..,"id":..,"frames":..,...}
String timelapseListJson();   // {"sd":..,"freeMB":..,"recording":..,"items":[...]}

// Number of frames in a timelapse, or -1 if there is no such timelapse.
int timelapseFrameCount(const char *id);
// Reads frame `n` (1-based; 0 or less means the last) into `buf`.
bool timelapseReadFrame(const char *id, int n, uint8_t *&buf, size_t &cap, size_t &len);
// Fails for the one being recorded.
bool timelapseDelete(const char *id);
// True for ids of the form the recorder makes: digits only.
bool timelapseIdValid(const char *id);
