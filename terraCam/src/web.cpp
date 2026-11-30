#include "web.h"
#include <WiFi.h>
#include "esp_http_server.h"
#include "camera.h"
#include "settings.h"
#include "timelapse.h"
#include "fluidnc_watch.h"
#include "page.h"

#define IR_LED_PIN 47
#define STATUS_LED_PIN 3

static const int MAX_VIEWERS = 4;
static const int MAX_DOWNLOADS = 2;
static volatile int downloads = 0;
static bool irOn = false;

void setIr(bool on)
{
    irOn = on;
    digitalWrite(IR_LED_PIN, on ? HIGH : LOW);
}
bool irIsOn() { return irOn; }

// ── Helpers ─────────────────────────────────────────────────────────────────

static void cors(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static esp_err_t sendJson(httpd_req_t *req, const String &json)
{
    cors(req);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json.c_str(), json.length());
}

static esp_err_t sendError(httpd_req_t *req, const char *status, const char *message)
{
    cors(req);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    String body = String("{\"error\":\"") + message + "\"}";
    return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t sendJpeg(httpd_req_t *req, const uint8_t *buf, size_t len)
{
    cors(req);
    httpd_resp_set_type(req, "image/jpeg");
    return httpd_resp_send(req, (const char *)buf, len);
}

static String urlDecode(const char *s)
{
    String out;
    for (; *s; ++s)
    {
        if (*s == '+') out += ' ';
        else if (*s == '%' && isxdigit((uint8_t)s[1]) && isxdigit((uint8_t)s[2]))
        {
            char hex[3] = {s[1], s[2], 0};
            out += (char)strtol(hex, nullptr, 16);
            s += 2;
        }
        else out += *s;
    }
    return out;
}

static bool formValue(const char *form, const char *key, String &out)
{
    char raw[200];
    if (httpd_query_key_value(form, key, raw, sizeof raw) != ESP_OK) return false;
    out = urlDecode(raw);
    return true;
}

// The query string, or "" when there is none.
static String query(httpd_req_t *req)
{
    size_t len = httpd_req_get_url_query_len(req);
    if (!len || len > 400) return "";
    char *q = (char *)malloc(len + 1);
    if (!q) return "";
    String out = httpd_req_get_url_query_str(req, q, len + 1) == ESP_OK ? String(q) : String();
    free(q);
    return out;
}

static String queryValue(httpd_req_t *req, const char *key, const char *fallback = "")
{
    String q = query(req), v;
    return q.length() && formValue(q.c_str(), key, v) ? v : String(fallback);
}

// ── Port 80 ─────────────────────────────────────────────────────────────────

static esp_err_t pageHandler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, PAGE_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t snapshotHandler(httpd_req_t *req)
{
    static uint8_t *buf = nullptr;
    static size_t cap = 0;
    size_t len = 0;
    if (!cameraFreshFrame(buf, cap, len)) return sendError(req, "500 Internal Server Error", "no picture");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=terracam.jpg");
    return sendJpeg(req, buf, len);
}

static esp_err_t statusHandler(httpd_req_t *req)
{
    const FrameSizeName *fs = frameSizeByName(settings.frameSize);
    FluidncState f = fluidncWatchState();
    char buf[640];
    snprintf(buf, sizeof buf,
             "{\"name\":\"terraCam\",\"version\":\"%s\",\"host\":\"%s\",\"ip\":\"%s\",\"ap\":%s,"
             "\"frameSize\":\"%s\",\"width\":%u,\"height\":%u,\"ir\":%s,\"viewers\":%d,"
             "\"maxViewers\":%d,\"rssi\":%d,\"uptime\":%lu,\"streamPort\":81,\"streamPath\":\"/stream\","
             "\"sd\":%s,\"sdFreeMB\":%lu,\"recording\":%s,"
             "\"plotter\":{\"host\":\"%s\",\"follow\":%s,\"connected\":%s,\"state\":\"%s\",\"job\":%s,\"percent\":%.1f}}",
             TERRACAM_VERSION, settings.host, (apMode ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str(),
             apMode ? "true" : "false", fs->name, fs->w, fs->h, irOn ? "true" : "false", (int)cameraViewers,
             MAX_VIEWERS, apMode ? 0 : WiFi.RSSI(), (unsigned long)(millis() / 1000),
             sdReady() ? "true" : "false", (unsigned long)(sdFreeBytes() >> 20),
             timelapseRecording() ? "true" : "false", settings.fluidncHost, settings.follow ? "true" : "false",
             f.connected ? "true" : "false", f.state, f.job ? "true" : "false", f.percent);
    return sendJson(req, buf);
}

static esp_err_t irHandler(httpd_req_t *req)
{
    String v = queryValue(req, "on");
    if (v.length()) setIr(v[0] == '1' || v[0] == 't');
    else setIr(!irOn);
    return sendJson(req, String("{\"ir\":") + (irOn ? "true" : "false") + "}");
}

static esp_err_t settingsGetHandler(httpd_req_t *req) { return sendJson(req, settings.toJson()); }

static esp_err_t settingsPostHandler(httpd_req_t *req)
{
    if (req->content_len > 1500) return sendError(req, "400 Bad Request", "too long");
    char body[1501];
    int got = 0;
    while (got < (int)req->content_len)
    {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n <= 0)
        {
            if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
            return ESP_FAIL;
        }
        got += n;
    }
    body[got] = 0;

    String v;
    bool restart = false;
    if (formValue(body, "ssid", v) && v != settings.ssid)
    {
        strlcpy(settings.ssid, v.c_str(), sizeof settings.ssid);
        restart = true;
    }
    if (formValue(body, "pass", v) && v.length()) // blank keeps the saved one
    {
        strlcpy(settings.pass, v.c_str(), sizeof settings.pass);
        restart = true;
    }
    if (formValue(body, "host", v) && v.length() && v != settings.host)
    {
        strlcpy(settings.host, v.c_str(), sizeof settings.host);
        restart = true;
    }
    if (formValue(body, "frameSize", v))
        strlcpy(settings.frameSize, frameSizeByName(v.c_str())->name, sizeof settings.frameSize);
    if (formValue(body, "quality", v)) settings.quality = constrain(v.toInt(), 4, 40);
    if (formValue(body, "maxFps", v)) settings.maxFps = constrain(v.toInt(), 1, 30);
    if (formValue(body, "hmirror", v)) settings.hmirror = v == "1";
    if (formValue(body, "vflip", v)) settings.vflip = v == "1";
    if (formValue(body, "irOnBoot", v)) settings.irOnBoot = v == "1";
    if (formValue(body, "tlInterval", v)) settings.tlInterval = constrain(v.toInt(), 1, 600);
    bool plotterChanged = false;
    if (formValue(body, "fluidncHost", v) && v != settings.fluidncHost)
    {
        strlcpy(settings.fluidncHost, v.c_str(), sizeof settings.fluidncHost);
        plotterChanged = true;
    }
    if (formValue(body, "follow", v) && (v == "1") != settings.follow)
    {
        settings.follow = v == "1";
        plotterChanged = true;
    }
    settings.save();
    cameraApplySettings();
    if (plotterChanged) fluidncWatchHostChanged();

    sendJson(req, String("{\"ok\":true,\"restart\":") + (restart ? "true" : "false") + "}");
    if (restart)
    {
        delay(500);
        ESP.restart();
    }
    return ESP_OK;
}

static esp_err_t optionsHandler(httpd_req_t *req)
{
    cors(req);
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, nullptr, 0);
}

// ── Timelapses ──────────────────────────────────────────────────────────────

static esp_err_t timelapseListHandler(httpd_req_t *req) { return sendJson(req, timelapseListJson()); }
static esp_err_t timelapseStatusHandler(httpd_req_t *req) { return sendJson(req, timelapseStatusJson()); }

static esp_err_t timelapseStartHandler(httpd_req_t *req)
{
    if (!sdReady()) return sendError(req, "409 Conflict", "no SD card");
    timelapseStart(queryValue(req, "job", "manual").c_str(), "manual");
    return sendJson(req, "{\"ok\":true}");
}

static esp_err_t timelapseStopHandler(httpd_req_t *req)
{
    timelapseStop("stopped");
    return sendJson(req, "{\"ok\":true}");
}

static esp_err_t timelapseFrameHandler(httpd_req_t *req)
{
    static uint8_t *buf = nullptr;
    static size_t cap = 0;
    size_t len = 0;
    String id = queryValue(req, "id");
    int n = queryValue(req, "n", "0").toInt();
    if (!timelapseReadFrame(id.c_str(), n, buf, cap, len)) return sendError(req, "404 Not Found", "no such frame");
    return sendJpeg(req, buf, len);
}

static esp_err_t timelapseDeleteHandler(httpd_req_t *req)
{
    String id = queryValue(req, "id");
    if (!timelapseDelete(id.c_str())) return sendError(req, "409 Conflict", "can't delete that one");
    return sendJson(req, "{\"ok\":true}");
}

// A small square picture for terraDial's round screen: live, or a
// timelapse frame when ?id= is given.
static esp_err_t dialHandler(httpd_req_t *req)
{
    static uint8_t *buf = nullptr;
    static size_t cap = 0;
    size_t len = 0;
    String id = queryValue(req, "id");
    bool ok = id.length() ? timelapseReadFrame(id.c_str(), queryValue(req, "n", "0").toInt(), buf, cap, len)
                          : cameraFreshFrame(buf, cap, len, 300);
    if (!ok) return sendError(req, "404 Not Found", "no picture");

    uint8_t *small = nullptr;
    size_t smallLen = 0;
    int size = queryValue(req, "size", "240").toInt();
    int rot = queryValue(req, "rot", "0").toInt();
    int quality = queryValue(req, "q", "60").toInt();
    if (!makeDialJpeg(buf, len, size, rot, quality, &small, &smallLen))
        return sendError(req, "500 Internal Server Error", "could not make the picture");
    esp_err_t res = sendJpeg(req, small, smallLen);
    free(small);
    return res;
}

// ── Port 81: live stream and timelapse downloads ────────────────────────────

static const char *BOUNDARY = "terracamframe";

static esp_err_t sendPart(httpd_req_t *req, const uint8_t *buf, size_t len, int number)
{
    char part[140];
    int hlen = number > 0
                   ? snprintf(part, sizeof part,
                              "--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\nX-Frame: %d\r\n\r\n",
                              BOUNDARY, (unsigned)len, number)
                   : snprintf(part, sizeof part, "--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                              BOUNDARY, (unsigned)len);
    esp_err_t res = httpd_resp_send_chunk(req, part, hlen);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)buf, len);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, "\r\n", 2);
    return res;
}

static void streamTask(void *arg)
{
    httpd_req_t *req = (httpd_req_t *)arg;
    cameraViewers = cameraViewers + 1;
    digitalWrite(STATUS_LED_PIN, HIGH);

    uint8_t *mine = nullptr;
    size_t cap = 0, len = 0;
    uint32_t seen = 0, waitedSince = millis();
    esp_err_t res = ESP_OK;
    while (res == ESP_OK)
    {
        if (cameraFrameSeq() == seen)
        {
            if (millis() - waitedSince > 5000) break; // camera stalled
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        seen = cameraFrameSeq();
        if (!cameraCopyLatest(mine, cap, len)) break;
        waitedSince = millis();
        res = sendPart(req, mine, len, 0);
    }
    free(mine);
    cameraViewers = cameraViewers - 1;
    if (cameraViewers <= 0) digitalWrite(STATUS_LED_PIN, LOW);
    httpd_req_async_handler_complete(req);
    vTaskDelete(nullptr);
}

// The live stream also needs frames taken while anyone watches.
static void captureTask(void *)
{
    for (;;)
    {
        if (cameraViewers <= 0)
        {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        uint32_t t0 = millis();
        if (!cameraCapture()) vTaskDelay(pdMS_TO_TICKS(100));
        uint32_t gap = 1000 / constrain(settings.maxFps, 1, 30);
        uint32_t took = millis() - t0;
        vTaskDelay(pdMS_TO_TICKS(took < gap ? gap - took : 1));
    }
}

struct DownloadJob
{
    httpd_req_t *req;
    char id[9];
    int from;
};

// Every frame of a timelapse, from ?from= on, as fast as the card reads.
// For one still recording, it keeps going until it has caught up.
static void downloadTask(void *arg)
{
    DownloadJob *job = (DownloadJob *)arg;
    downloads = downloads + 1;
    uint8_t *buf = nullptr;
    size_t cap = 0, len = 0;
    esp_err_t res = ESP_OK;
    int count = timelapseFrameCount(job->id);
    for (int n = max(1, job->from); res == ESP_OK; n++)
    {
        if (n > count) count = timelapseFrameCount(job->id); // still recording?
        if (n > count) break;
        if (!timelapseReadFrame(job->id, n, buf, cap, len)) break;
        res = sendPart(job->req, buf, len, n);
        vTaskDelay(1);
    }
    if (res == ESP_OK)
    {
        char closing[32];
        int l = snprintf(closing, sizeof closing, "--%s--\r\n", BOUNDARY);
        httpd_resp_send_chunk(job->req, closing, l);
        httpd_resp_send_chunk(job->req, nullptr, 0);
    }
    free(buf);
    downloads = downloads - 1;
    httpd_req_async_handler_complete(job->req);
    free(job);
    vTaskDelete(nullptr);
}

static esp_err_t beginMultipart(httpd_req_t *req)
{
    cors(req);
    char type[64];
    snprintf(type, sizeof type, "multipart/x-mixed-replace;boundary=%s", BOUNDARY);
    httpd_resp_set_type(req, type);
    return ESP_OK;
}

static esp_err_t streamHandler(httpd_req_t *req)
{
    if (cameraViewers >= MAX_VIEWERS) return sendError(req, "503 Service Unavailable", "too many viewers");
    beginMultipart(req);
    httpd_resp_set_hdr(req, "X-Framerate", String(settings.maxFps).c_str());
    httpd_req_t *copy = nullptr;
    if (httpd_req_async_handler_begin(req, &copy) != ESP_OK) return ESP_FAIL;
    if (xTaskCreatePinnedToCore(streamTask, "stream", 6144, copy, 5, nullptr, 1) != pdPASS)
    {
        httpd_req_async_handler_complete(copy);
        return ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t downloadHandler(httpd_req_t *req)
{
    String id = queryValue(req, "id");
    int count = timelapseFrameCount(id.c_str());
    if (count < 0) return sendError(req, "404 Not Found", "no such timelapse");
    if (downloads >= MAX_DOWNLOADS) return sendError(req, "503 Service Unavailable", "busy");
    beginMultipart(req);
    static char countText[12];
    snprintf(countText, sizeof countText, "%d", count);
    httpd_resp_set_hdr(req, "X-Frame-Count", countText);

    DownloadJob *job = (DownloadJob *)malloc(sizeof(DownloadJob));
    if (!job) return ESP_FAIL;
    strlcpy(job->id, id.c_str(), sizeof job->id);
    job->from = queryValue(req, "from", "1").toInt();
    if (httpd_req_async_handler_begin(req, &job->req) != ESP_OK)
    {
        free(job);
        return ESP_FAIL;
    }
    if (xTaskCreatePinnedToCore(downloadTask, "download", 6144, job, 3, nullptr, 1) != pdPASS)
    {
        httpd_req_async_handler_complete(job->req);
        free(job);
        return ESP_FAIL;
    }
    return ESP_OK;
}

void webBegin()
{
    pinMode(IR_LED_PIN, OUTPUT);
    pinMode(STATUS_LED_PIN, OUTPUT);
    digitalWrite(STATUS_LED_PIN, LOW);

    httpd_config_t web = HTTPD_DEFAULT_CONFIG();
    web.server_port = 80;
    web.ctrl_port = 32768;
    web.max_open_sockets = 5;
    web.lru_purge_enable = true;
    web.max_uri_handlers = 24;
    web.stack_size = 8192;
    httpd_handle_t webServer = nullptr;
    if (httpd_start(&webServer, &web) == ESP_OK)
    {
        const httpd_uri_t uris[] = {
            {"/", HTTP_GET, pageHandler, nullptr},
            {"/snapshot", HTTP_GET, snapshotHandler, nullptr},
            {"/capture", HTTP_GET, snapshotHandler, nullptr}, // CameraWebServer's name for it
            {"/status", HTTP_GET, statusHandler, nullptr},
            {"/settings", HTTP_GET, settingsGetHandler, nullptr},
            {"/settings", HTTP_POST, settingsPostHandler, nullptr},
            {"/settings", HTTP_OPTIONS, optionsHandler, nullptr},
            {"/ir", HTTP_POST, irHandler, nullptr},
            {"/ir", HTTP_GET, irHandler, nullptr},
            {"/timelapses", HTTP_GET, timelapseListHandler, nullptr},
            {"/timelapse", HTTP_GET, timelapseStatusHandler, nullptr},
            {"/timelapse/start", HTTP_POST, timelapseStartHandler, nullptr},
            {"/timelapse/stop", HTTP_POST, timelapseStopHandler, nullptr},
            {"/timelapses/frame", HTTP_GET, timelapseFrameHandler, nullptr},
            {"/timelapses/delete", HTTP_POST, timelapseDeleteHandler, nullptr},
            {"/timelapse/start", HTTP_OPTIONS, optionsHandler, nullptr},
            {"/timelapse/stop", HTTP_OPTIONS, optionsHandler, nullptr},
            {"/timelapses/delete", HTTP_OPTIONS, optionsHandler, nullptr},
            {"/dial.jpg", HTTP_GET, dialHandler, nullptr},
        };
        for (auto &u : uris) httpd_register_uri_handler(webServer, &u);
    }

    httpd_config_t stream = HTTPD_DEFAULT_CONFIG();
    stream.server_port = 81;
    stream.ctrl_port = 32769;
    stream.max_open_sockets = MAX_VIEWERS + MAX_DOWNLOADS + 1;
    stream.lru_purge_enable = false; // never cut a viewer off for a newcomer
    stream.send_wait_timeout = 10;
    httpd_handle_t streamServer = nullptr;
    if (httpd_start(&streamServer, &stream) == ESP_OK)
    {
        httpd_uri_t live = {"/stream", HTTP_GET, streamHandler, nullptr};
        httpd_uri_t dl = {"/timelapses/download", HTTP_GET, downloadHandler, nullptr};
        httpd_register_uri_handler(streamServer, &live);
        httpd_register_uri_handler(streamServer, &dl);
    }

    xTaskCreatePinnedToCore(captureTask, "capture", 4096, nullptr, 6, nullptr, 0);
}
