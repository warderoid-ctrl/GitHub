#pragma once
#include <Arduino.h>

// The plotter's USB serial port, with the ESP32-S3 as the USB host.
//
// An EBB is a USB CDC-ACM device (a virtual COM port). Arduino-ESP32 has no
// host-side serial class, so this drives the IDF USB Host Library directly:
// find the device's bulk IN and OUT endpoints, keep a read always pending,
// and hand the bytes over through a stream buffer. Plugging and unplugging
// are handled; nothing else needs to know they happened beyond present().
namespace UsbEbb
{
void begin();
bool present();
bool write(const char *data, size_t len);
int read(char *buf, size_t max, uint32_t timeoutMs);
// "04D8:FD92" of whatever is plugged in, or "" -- for the setup page.
const char *deviceId();
}
