#pragma once
#include <Arduino.h>
#include "esp_camera.h"

struct FrameSizeName
{
    const char *name;
    framesize_t size;
    uint16_t w, h;
};

// Looks a resolution up by name ("SVGA"); unknown names give SVGA.
const FrameSizeName *frameSizeByName(const char *name);

bool cameraBegin();
// Resolution, quality and flips from settings; safe while running.
void cameraApplySettings();

// Takes a fresh frame into the shared buffer. False if the camera gave none.
bool cameraCapture();
// Copies the newest frame into `buf` (grown in PSRAM as needed); its length
// goes in `len`. Returns false when there is no frame yet.
bool cameraCopyLatest(uint8_t *&buf, size_t &cap, size_t &len);
// A frame no older than `maxAgeMs`: the stream's newest if it is that fresh,
// otherwise a new one is taken.
bool cameraFreshFrame(uint8_t *&buf, size_t &cap, size_t &len, uint32_t maxAgeMs = 500);

uint32_t cameraFrameSeq();
// Viewers of /stream: while there are any, frames are taken continuously.
extern volatile int cameraViewers;

// Grows a PSRAM buffer to hold at least `need` bytes.
bool growBuffer(uint8_t *&buf, size_t &cap, size_t need);

// For terraDial: a JPEG cut to a centred square of `size` px, turned by
// `rotation` (0/90/180/270), at JPEG `quality` (1-100). `*out` is malloc'd;
// the caller frees it.
bool makeDialJpeg(const uint8_t *jpg, size_t len, int size, int rotation, int quality, uint8_t **out,
                  size_t *outLen);
