#include "timelapse.h"
#include <SD.h>
#include <SPI.h>
#include <ArduinoJson.h>
#include <time.h>
#include <vector>
#include "camera.h"
#include "settings.h"

// DFR1154 microSD slot, on SPI (pins from DFRobot's examples).
#define SD_SCK 12
#define SD_MISO 13
#define SD_MOSI 11
#define SD_CS 10

static const char *ROOT = "/timelapse";
// Recording stops when the card has less than this left.
static const uint64_t MIN_FREE = 50ULL * 1024 * 1024;

static SPIClass sdSpi(FSPI);
static bool sdOk = false;
static SemaphoreHandle_t sdMutex;

void sdLock() { xSemaphoreTake(sdMutex, portMAX_DELAY); }
void sdUnlock() { xSemaphoreGive(sdMutex); }

bool sdBegin()
{
    sdMutex = xSemaphoreCreateMutex();
    sdSpi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    sdOk = SD.begin(SD_CS, sdSpi, 20000000);
    if (!sdOk)
    {
        Serial.println("[sd] no card");
        return false;
    }
    if (!SD.exists(ROOT)) SD.mkdir(ROOT);
    Serial.printf("[sd] %llu MB free of %llu MB\n", sdFreeBytes() >> 20, sdTotalBytes() >> 20);
    return true;
}

bool sdReady() { return sdOk; }
uint64_t sdFreeBytes() { return sdOk ? SD.totalBytes() - SD.usedBytes() : 0; }
uint64_t sdTotalBytes() { return sdOk ? SD.totalBytes() : 0; }

bool timelapseIdValid(const char *id)
{
    if (!id || !*id || strlen(id) > 8) return false;
    for (const char *p = id; *p; ++p)
        if (!isdigit((uint8_t)*p)) return false;
    return true;
}

static String folder(const char *id) { return String(ROOT) + "/" + id; }
static String framePath(const char *id, int n)
{
    char name[16];
    snprintf(name, sizeof name, "/%05d.jpg", n);
    return folder(id) + name;
}

static time_t nowOrZero()
{
    time_t t = time(nullptr);
    return t > 1700000000 ? t : 0; // 0 until the clock is set from the network
}

// ── Recorder state (owned by the recorder task) ─────────────────────────────

struct Recording
{
    bool active = false;
    bool paused = false;
    char id[9] = "";
    char job[96] = "";
    char trigger[12] = "";
    time_t started = 0;
    uint32_t startedMs = 0;
    int frames = 0;
    uint16_t interval = 5;
    uint32_t lastShotMs = 0;
};

static Recording rec;
static SemaphoreHandle_t recMutex; // guards rec against readers on other tasks

// Requests from other tasks, picked up by the recorder.
static volatile bool startWanted = false, stopWanted = false;
static char wantJob[96], wantTrigger[12], stopReason[24];

static void writeInfo(bool finished, const char *reason)
{
    JsonDocument doc;
    doc["id"] = rec.id;
    doc["job"] = rec.job;
    doc["trigger"] = rec.trigger;
    doc["started"] = (uint32_t)rec.started;
    doc["ended"] = finished ? (uint32_t)nowOrZero() : 0;
    doc["durationS"] = (millis() - rec.startedMs) / 1000;
    doc["interval"] = rec.interval;
    doc["frames"] = rec.frames;
    const FrameSizeName *fs = frameSizeByName(settings.frameSize);
    doc["width"] = fs->w;
    doc["height"] = fs->h;
    doc["recording"] = !finished;
    if (reason) doc["endedBy"] = reason;

    sdLock();
    File f = SD.open(folder(rec.id) + "/info.json", FILE_WRITE);
    if (f)
    {
        serializeJson(doc, f);
        f.close();
    }
    sdUnlock();
}

// The next free id: one more than the highest folder number on the card.
static void nextId(char *out, size_t len)
{
    int highest = 0;
    sdLock();
    File dir = SD.open(ROOT);
    if (dir)
    {
        for (File e = dir.openNextFile(); e; e = dir.openNextFile())
        {
            if (e.isDirectory() && timelapseIdValid(e.name())) highest = max(highest, atoi(e.name()));
            e.close();
        }
        dir.close();
    }
    sdUnlock();
    snprintf(out, len, "%04d", highest + 1);
}

static bool shoot()
{
    static uint8_t *buf = nullptr;
    static size_t cap = 0;
    size_t len = 0;
    if (!cameraFreshFrame(buf, cap, len)) return false;
    sdLock();
    File f = SD.open(framePath(rec.id, rec.frames + 1), FILE_WRITE);
    bool ok = f && f.write(buf, len) == len;
    if (f) f.close();
    sdUnlock();
    if (!ok) return false;
    xSemaphoreTake(recMutex, portMAX_DELAY);
    rec.frames++;
    rec.lastShotMs = millis();
    xSemaphoreGive(recMutex);
    if (rec.frames % 10 == 0) writeInfo(false, nullptr); // survives a power cut
    return true;
}

static void beginRecording()
{
    if (!sdOk) return;
    if (sdFreeBytes() < MIN_FREE)
    {
        Serial.println("[tl] card full, not recording");
        return;
    }
    Recording next;
    nextId(next.id, sizeof next.id);
    strlcpy(next.job, wantJob, sizeof next.job);
    strlcpy(next.trigger, wantTrigger, sizeof next.trigger);
    next.started = nowOrZero();
    next.startedMs = millis();
    next.interval = constrain(settings.tlInterval, 1, 600);
    next.active = true;

    sdLock();
    bool made = SD.mkdir(folder(next.id));
    sdUnlock();
    if (!made)
    {
        Serial.println("[tl] could not make a folder");
        return;
    }
    xSemaphoreTake(recMutex, portMAX_DELAY);
    rec = next;
    xSemaphoreGive(recMutex);
    writeInfo(false, nullptr);
    Serial.printf("[tl] recording %s (%s)\n", rec.id, rec.job);
    shoot(); // the blank sheet
}

static void endRecording(const char *reason)
{
    if (!rec.active) return;
    // Let the carriage settle and the pen lift before the last picture.
    vTaskDelay(pdMS_TO_TICKS(1500));
    shoot();
    writeInfo(true, reason);
    Serial.printf("[tl] %s done, %d frames (%s)\n", rec.id, rec.frames, reason);
    xSemaphoreTake(recMutex, portMAX_DELAY);
    rec.active = false;
    rec.paused = false;
    xSemaphoreGive(recMutex);
}

static void recorderTask(void *)
{
    for (;;)
    {
        if (stopWanted)
        {
            stopWanted = false;
            endRecording(stopReason);
        }
        if (startWanted)
        {
            startWanted = false;
            if (rec.active) endRecording("new job");
            beginRecording();
        }
        if (rec.active && !rec.paused && millis() - rec.lastShotMs >= rec.interval * 1000UL)
        {
            if (!shoot()) vTaskDelay(pdMS_TO_TICKS(500));
            if (sdFreeBytes() < MIN_FREE) endRecording("card full");
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void timelapseBegin()
{
    recMutex = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(recorderTask, "timelapse", 6144, nullptr, 4, nullptr, 1);
}

bool timelapseStart(const char *job, const char *trigger)
{
    if (!sdOk) return false;
    strlcpy(wantJob, job && *job ? job : "untitled", sizeof wantJob);
    strlcpy(wantTrigger, trigger ? trigger : "manual", sizeof wantTrigger);
    startWanted = true;
    return true;
}

void timelapseStop(const char *reason)
{
    strlcpy(stopReason, reason ? reason : "stopped", sizeof stopReason);
    stopWanted = true;
}

void timelapsePause(bool paused)
{
    xSemaphoreTake(recMutex, portMAX_DELAY);
    rec.paused = paused;
    xSemaphoreGive(recMutex);
}

bool timelapseRecording() { return rec.active; }

static void addCurrent(JsonObject o)
{
    xSemaphoreTake(recMutex, portMAX_DELAY);
    o["id"] = rec.id;
    o["job"] = rec.job;
    o["frames"] = rec.frames;
    o["paused"] = rec.paused;
    o["interval"] = rec.interval;
    o["started"] = (uint32_t)rec.started;
    o["durationS"] = (millis() - rec.startedMs) / 1000;
    xSemaphoreGive(recMutex);
}

String timelapseStatusJson()
{
    JsonDocument doc;
    doc["sd"] = sdOk;
    doc["recording"] = rec.active;
    if (rec.active) addCurrent(doc["current"].to<JsonObject>());
    String out;
    serializeJson(doc, out);
    return out;
}

String timelapseListJson()
{
    JsonDocument doc;
    doc["sd"] = sdOk;
    doc["freeMB"] = (uint32_t)(sdFreeBytes() >> 20);
    doc["totalMB"] = (uint32_t)(sdTotalBytes() >> 20);
    doc["recording"] = rec.active;
    if (rec.active) addCurrent(doc["current"].to<JsonObject>());
    JsonArray items = doc["items"].to<JsonArray>();
    if (!sdOk)
    {
        String out;
        serializeJson(doc, out);
        return out;
    }

    sdLock();
    File dir = SD.open(ROOT);
    if (dir)
    {
        for (File e = dir.openNextFile(); e; e = dir.openNextFile())
        {
            if (!e.isDirectory() || !timelapseIdValid(e.name()))
            {
                e.close();
                continue;
            }
            String id = e.name();
            e.close();
            JsonObject item = items.add<JsonObject>();
            File info = SD.open(folder(id.c_str()) + "/info.json");
            JsonDocument saved;
            if (info && deserializeJson(saved, info) == DeserializationError::Ok)
            {
                for (JsonPair kv : saved.as<JsonObject>()) item[kv.key()] = kv.value();
            }
            if (info) info.close();
            item["id"] = id;
            bool current = rec.active && id == rec.id;
            item["recording"] = current;
            if (current) item["frames"] = rec.frames;
        }
        dir.close();
    }
    sdUnlock();

    String out;
    serializeJson(doc, out);
    return out;
}

// Frame count from info.json, checked against the card: after a power cut
// info.json can be up to ten frames behind.
int timelapseFrameCount(const char *id)
{
    if (!sdOk || !timelapseIdValid(id)) return -1;
    if (rec.active && strcmp(id, rec.id) == 0) return rec.frames;
    sdLock();
    int n = -1;
    if (SD.exists(folder(id)))
    {
        n = 0;
        File info = SD.open(folder(id) + "/info.json");
        JsonDocument saved;
        if (info && deserializeJson(saved, info) == DeserializationError::Ok) n = saved["frames"] | 0;
        if (info) info.close();
        while (SD.exists(framePath(id, n + 1))) n++;
    }
    sdUnlock();
    return n;
}

bool timelapseReadFrame(const char *id, int n, uint8_t *&buf, size_t &cap, size_t &len)
{
    if (!timelapseIdValid(id)) return false;
    if (n <= 0) n = timelapseFrameCount(id);
    if (n <= 0) return false;
    sdLock();
    File f = SD.open(framePath(id, n));
    bool ok = f && growBuffer(buf, cap, f.size());
    if (ok)
    {
        len = f.read(buf, f.size());
        ok = len == f.size();
    }
    if (f) f.close();
    sdUnlock();
    return ok;
}

bool timelapseDelete(const char *id)
{
    if (!sdOk || !timelapseIdValid(id)) return false;
    if (rec.active && strcmp(id, rec.id) == 0) return false;
    String dirPath = folder(id);
    sdLock();
    File dir = SD.open(dirPath);
    bool ok = dir && dir.isDirectory();
    if (ok)
    {
        // Names first, then removal: removing while walking the folder can skip entries.
        std::vector<String> names;
        for (File e = dir.openNextFile(); e; e = dir.openNextFile())
        {
            names.push_back(e.name());
            e.close();
        }
        dir.close();
        for (auto &name : names) SD.remove(dirPath + "/" + name);
        ok = SD.rmdir(dirPath);
    }
    else if (dir) dir.close();
    sdUnlock();
    return ok;
}
