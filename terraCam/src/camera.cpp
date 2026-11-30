// The camera, and the one shared copy of its newest frame. Only this file
// calls esp_camera_fb_get, under camLock; everything else copies frames out
// of the shared buffer under frameLock.

#include "camera.h"
#include "settings.h"
#include "img_converters.h"

// ── DFR1154 pins (from DFRobot's own examples) ──────────────────────────────
#define PWDN_GPIO_NUM -1
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 5
#define SIOD_GPIO_NUM 8
#define SIOC_GPIO_NUM 9
#define Y9_GPIO_NUM 4
#define Y8_GPIO_NUM 6
#define Y7_GPIO_NUM 7
#define Y6_GPIO_NUM 14
#define Y5_GPIO_NUM 17
#define Y4_GPIO_NUM 21
#define Y3_GPIO_NUM 18
#define Y2_GPIO_NUM 16
#define VSYNC_GPIO_NUM 1
#define HREF_GPIO_NUM 2
#define PCLK_GPIO_NUM 15

static const FrameSizeName kFrameSizes[] = {
    {"QVGA", FRAMESIZE_QVGA, 320, 240},   {"VGA", FRAMESIZE_VGA, 640, 480},
    {"SVGA", FRAMESIZE_SVGA, 800, 600},   {"XGA", FRAMESIZE_XGA, 1024, 768},
    {"HD", FRAMESIZE_HD, 1280, 720},      {"SXGA", FRAMESIZE_SXGA, 1280, 1024},
    {"UXGA", FRAMESIZE_UXGA, 1600, 1200}, {"QXGA", FRAMESIZE_QXGA, 2048, 1536},
};

const FrameSizeName *frameSizeByName(const char *name)
{
    for (auto &f : kFrameSizes)
        if (strcasecmp(f.name, name) == 0) return &f;
    return &kFrameSizes[2]; // SVGA
}

volatile int cameraViewers = 0;

static SemaphoreHandle_t camLock;
static SemaphoreHandle_t frameLock;
static uint8_t *frameBuf = nullptr;
static size_t frameLen = 0, frameCap = 0;
static volatile uint32_t frameSeq = 0;
static volatile uint32_t frameAt = 0;

bool growBuffer(uint8_t *&buf, size_t &cap, size_t need)
{
    if (need <= cap) return true;
    uint8_t *grown = (uint8_t *)ps_realloc(buf, need + 16384);
    if (!grown) return false;
    buf = grown;
    cap = need + 16384;
    return true;
}

void cameraApplySettings()
{
    sensor_t *s = esp_camera_sensor_get();
    if (!s) return;
    xSemaphoreTake(camLock, portMAX_DELAY);
    s->set_framesize(s, frameSizeByName(settings.frameSize)->size);
    s->set_quality(s, constrain(settings.quality, 4, 40));
    s->set_hmirror(s, settings.hmirror ? 1 : 0);
    s->set_vflip(s, settings.vflip ? 1 : 0);
    xSemaphoreGive(camLock);
}

bool cameraBegin()
{
    camLock = xSemaphoreCreateMutex();
    frameLock = xSemaphoreCreateMutex();

    camera_config_t c = {};
    c.ledc_channel = LEDC_CHANNEL_0;
    c.ledc_timer = LEDC_TIMER_0;
    c.pin_d0 = Y2_GPIO_NUM;
    c.pin_d1 = Y3_GPIO_NUM;
    c.pin_d2 = Y4_GPIO_NUM;
    c.pin_d3 = Y5_GPIO_NUM;
    c.pin_d4 = Y6_GPIO_NUM;
    c.pin_d5 = Y7_GPIO_NUM;
    c.pin_d6 = Y8_GPIO_NUM;
    c.pin_d7 = Y9_GPIO_NUM;
    c.pin_xclk = XCLK_GPIO_NUM;
    c.pin_pclk = PCLK_GPIO_NUM;
    c.pin_vsync = VSYNC_GPIO_NUM;
    c.pin_href = HREF_GPIO_NUM;
    c.pin_sccb_sda = SIOD_GPIO_NUM;
    c.pin_sccb_scl = SIOC_GPIO_NUM;
    c.pin_pwdn = PWDN_GPIO_NUM;
    c.pin_reset = RESET_GPIO_NUM;
    c.xclk_freq_hz = 20000000;
    c.pixel_format = PIXFORMAT_JPEG;
    // Buffers sized for the largest picture, so the resolution can be
    // changed later without restarting the camera.
    c.frame_size = FRAMESIZE_QXGA;
    c.jpeg_quality = 10;
    c.fb_count = 2;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_LATEST;

    esp_err_t err = esp_camera_init(&c);
    if (err != ESP_OK)
    {
        Serial.printf("[cam] init failed: 0x%x\n", err);
        return false;
    }
    cameraApplySettings();
    Serial.printf("[cam] ready, %s\n", settings.frameSize);
    return true;
}

bool cameraCapture()
{
    xSemaphoreTake(camLock, portMAX_DELAY);
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb)
    {
        xSemaphoreGive(camLock);
        return false;
    }
    xSemaphoreTake(frameLock, portMAX_DELAY);
    bool ok = growBuffer(frameBuf, frameCap, fb->len);
    if (ok)
    {
        memcpy(frameBuf, fb->buf, fb->len);
        frameLen = fb->len;
        frameSeq = frameSeq + 1;
        frameAt = millis();
    }
    xSemaphoreGive(frameLock);
    esp_camera_fb_return(fb);
    xSemaphoreGive(camLock);
    return ok;
}

bool cameraCopyLatest(uint8_t *&buf, size_t &cap, size_t &len)
{
    xSemaphoreTake(frameLock, portMAX_DELAY);
    bool ok = frameLen > 0 && growBuffer(buf, cap, frameLen);
    if (ok)
    {
        memcpy(buf, frameBuf, frameLen);
        len = frameLen;
    }
    xSemaphoreGive(frameLock);
    return ok;
}

bool cameraFreshFrame(uint8_t *&buf, size_t &cap, size_t &len, uint32_t maxAgeMs)
{
    bool fresh = cameraViewers > 0 && frameLen && millis() - frameAt < maxAgeMs;
    if (!fresh && !cameraCapture()) return false;
    return cameraCopyLatest(buf, cap, len);
}

uint32_t cameraFrameSeq() { return frameSeq; }

// ── Dial pictures ───────────────────────────────────────────────────────────

// Width and height from a JPEG's start-of-frame marker.
static bool jpegSize(const uint8_t *p, size_t len, int &w, int &h)
{
    size_t i = 2;
    while (i + 9 < len)
    {
        if (p[i] != 0xFF)
        {
            i++;
            continue;
        }
        uint8_t m = p[i + 1];
        if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7))
        {
            i += 2;
            continue;
        }
        uint16_t seg = (p[i + 2] << 8) | p[i + 3];
        if (m >= 0xC0 && m <= 0xC3)
        {
            h = (p[i + 5] << 8) | p[i + 6];
            w = (p[i + 7] << 8) | p[i + 8];
            return w > 0 && h > 0;
        }
        i += 2 + seg;
    }
    return false;
}

bool makeDialJpeg(const uint8_t *jpg, size_t len, int size, int rotation, int quality, uint8_t **out,
                  size_t *outLen)
{
    int w = 0, h = 0;
    if (!jpegSize(jpg, len, w, h)) return false;
    size = constrain(size, 64, 480);

    // Decode at the smallest scale that still covers `size`.
    int side = min(w, h);
    esp_jpeg_image_scale_t scale = JPG_SCALE_NONE;
    int div = 1;
    if (side / 8 >= size) scale = JPG_SCALE_8X, div = 8;
    else if (side / 4 >= size) scale = JPG_SCALE_4X, div = 4;
    else if (side / 2 >= size) scale = JPG_SCALE_2X, div = 2;
    int dw = w / div, dh = h / div;

    uint16_t *rgb = (uint16_t *)ps_malloc((size_t)dw * dh * 2);
    if (!rgb) return false;
    if (!jpg2rgb565_bounded(jpg, len, (uint8_t *)rgb, (size_t)dw * dh * 2, scale))
    {
        free(rgb);
        return false;
    }

    // Centred square, resampled to size x size and turned.
    int sq = min(dw, dh);
    int x0 = (dw - sq) / 2, y0 = (dh - sq) / 2;
    uint16_t *outPx = (uint16_t *)ps_malloc((size_t)size * size * 2);
    if (!outPx)
    {
        free(rgb);
        return false;
    }
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            // (u, v): where this output pixel comes from in the unturned square.
            int u, v;
            switch (rotation)
            {
                case 90: u = y, v = size - 1 - x; break;
                case 180: u = size - 1 - x, v = size - 1 - y; break;
                case 270: u = size - 1 - y, v = x; break;
                default: u = x, v = y; break;
            }
            int sx = x0 + u * sq / size, sy = y0 + v * sq / size;
            outPx[y * size + x] = rgb[sy * dw + sx];
        }
    }
    free(rgb);

    bool ok = fmt2jpg((uint8_t *)outPx, (size_t)size * size * 2, size, size, PIXFORMAT_RGB565,
                      constrain(quality, 1, 100), out, outLen);
    free(outPx);
    return ok;
}
