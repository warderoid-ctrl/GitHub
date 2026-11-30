// Connection handling follows terraDial's FluidNC client
// (theworkisthework/terraDial, src/net/fluidnc_client.cpp): ask the firmware
// which port its WebSocket is on, open it with ?independent_session=1 so it
// doesn't kick terraDial or terraForge off, and turn on auto-reporting.

#include "fluidnc_watch.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WebSocketsClient.h>
#include "settings.h"
#include "timelapse.h"

static WebSocketsClient ws;
static FluidncState st;
static SemaphoreHandle_t stMutex;

static volatile bool hostChanged = false;
static bool wsBegun = false;
static bool portGuessed = false;
static uint32_t wsBeganAt = 0;
static uint32_t lastResolveTry = 0;
static uint32_t lastReportAt = 0;
static uint32_t lastPollAt = 0;
static IPAddress ip;
static uint16_t httpPort = 80, wsPort = 80;

// Job tracking for the timelapse.
static bool recordingJob = false;
static int jobSeen = 0;            // reports in a row that showed a job
static uint32_t jobGoneSince = 0;  // when reports stopped showing one
static uint32_t lostSince = 0;     // when the socket dropped mid-job
static const uint32_t JOB_END_MS = 4000;
static const uint32_t LOST_GIVE_UP_MS = 120000;

static char line[300];
static size_t lineLen = 0;

FluidncState fluidncWatchState()
{
    xSemaphoreTake(stMutex, portMAX_DELAY);
    FluidncState copy = st;
    xSemaphoreGive(stMutex);
    return copy;
}

void fluidncWatchHostChanged() { hostChanged = true; }

static bool resolveHost()
{
    char name[64];
    strlcpy(name, settings.fluidncHost, sizeof name);
    httpPort = 80;
    char *colon = strchr(name, ':');
    if (colon)
    {
        *colon = 0;
        httpPort = atoi(colon + 1) ?: 80;
    }
    if (!name[0]) return false;
    if (ip.fromString(name)) return true;
    size_t n = strlen(name);
    if (n > 6 && strcasecmp(name + n - 6, ".local") == 0)
    {
        name[n - 6] = 0;
        IPAddress found = MDNS.queryHost(name, 2000);
        if (found == IPAddress()) return false;
        ip = found;
        return true;
    }
    return WiFi.hostByName(name, ip) == 1;
}

// [ESP800] names the socket port: "webcommunication: Sync: <port>".
static uint16_t probeWsPort()
{
    HTTPClient http;
    http.setTimeout(3000);
    http.setConnectTimeout(3000);
    char url[96];
    snprintf(url, sizeof url, "http://%s:%u/command?plain=%%5BESP800%%5D", ip.toString().c_str(), httpPort);
    if (!http.begin(url)) return 0;
    int code = http.GET();
    String body = code == HTTP_CODE_OK ? http.getString() : String();
    http.end();
    if (!body.length()) return 0;

    int major = -1;
    int fw = body.indexOf("FW version");
    if (fw >= 0)
    {
        int i = fw + 10;
        while (i < (int)body.length() && !isdigit((unsigned char)body[i])) i++;
        if (i < (int)body.length()) major = atoi(body.c_str() + i);
    }
    int wc = body.indexOf("webcommunication");
    if (wc >= 0)
    {
        int sync = body.indexOf("Sync:", wc);
        int end = body.indexOf('#', wc);
        if (sync >= 0 && (end < 0 || sync < end))
        {
            long port = strtol(body.c_str() + sync + 5, nullptr, 10);
            if (port > 0 && port <= 65535) return (uint16_t)port;
        }
    }
    if (major >= 4) return httpPort;
    if (major >= 0) return 81;
    return 0;
}

static const char *baseName(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

// What the timelapse should do now that a status report has come in.
static void followJob(const FluidncState &now)
{
    if (!settings.follow) return;
    bool running = !strncmp(now.state, "Run", 3) || !strncmp(now.state, "Hold", 4);
    bool job = running && now.job;

    if (job)
    {
        jobGoneSince = 0;
        if (!recordingJob && ++jobSeen >= 2) // two reports in a row, not a blip
        {
            recordingJob = timelapseStart(baseName(now.file), "fluidnc");
        }
        if (recordingJob) timelapsePause(!strncmp(now.state, "Hold", 4));
        return;
    }
    jobSeen = 0;
    if (!recordingJob) return;
    // A job's last moves can report Idle for a moment; only a steady Idle ends it.
    if (!jobGoneSince) jobGoneSince = millis();
    if (millis() - jobGoneSince >= JOB_END_MS)
    {
        timelapseStop(!strncmp(now.state, "Alarm", 5) ? "alarm" : "job ended");
        recordingJob = false;
        jobGoneSince = 0;
    }
}

// One status report: <State|MPos:...|FS:...|SD:pct,filename>
static void handleStatus(const char *s)
{
    FluidncState now = fluidncWatchState();
    now.connected = true;
    const char *end = strpbrk(s + 1, "|>");
    size_t n = end ? (size_t)(end - s - 1) : 0;
    n = min(n, sizeof now.state - 1);
    memcpy(now.state, s + 1, n);
    now.state[n] = 0;
    char *colon = strchr(now.state, ':'); // "Hold:0" -> "Hold"
    if (colon) *colon = 0;

    const char *sd = strstr(s, "SD:");
    now.job = sd != nullptr;
    now.percent = -1;
    if (sd)
    {
        now.percent = atof(sd + 3);
        const char *comma = strchr(sd + 3, ',');
        size_t i = 0;
        if (comma)
            for (comma++; *comma && *comma != '|' && *comma != '>' && i < sizeof now.file - 1;) now.file[i++] = *comma++;
        now.file[i] = 0;
    }
    lastReportAt = millis();
    lostSince = 0;

    xSemaphoreTake(stMutex, portMAX_DELAY);
    st = now;
    xSemaphoreGive(stMutex);
    followJob(now);
}

static void endLine()
{
    if (!lineLen) return;
    line[lineLen] = 0;
    char *lt = strchr(line, '<');
    if (lt && strchr(lt, '>')) handleStatus(lt);
    lineLen = 0;
}

static void ingest(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++)
    {
        char c = (char)data[i];
        if (c == '\n' || c == '\r') endLine();
        else if (lineLen < sizeof line - 1) line[lineLen++] = c;
    }
}

static void onWsEvent(WStype_t type, uint8_t *payload, size_t length)
{
    switch (type)
    {
        case WStype_CONNECTED:
            Serial.println("[fluidnc] connected");
            lineLen = 0;
            xSemaphoreTake(stMutex, portMAX_DELAY);
            st.connected = true;
            xSemaphoreGive(stMutex);
            portGuessed = false;
            // Auto-reporting is per-channel and forgotten across reconnects.
            ws.sendTXT("$Report/Interval=500\n");
            ws.sendTXT("?");
            break;
        case WStype_DISCONNECTED:
            xSemaphoreTake(stMutex, portMAX_DELAY);
            if (st.connected) Serial.println("[fluidnc] disconnected");
            st.connected = false;
            xSemaphoreGive(stMutex);
            if (recordingJob && !lostSince) lostSince = millis();
            lineLen = 0;
            break;
        case WStype_TEXT:
        case WStype_BIN:
            ingest(payload, length);
            endLine();
            break;
        case WStype_FRAGMENT_TEXT_START:
        case WStype_FRAGMENT_BIN_START:
        case WStype_FRAGMENT:
            ingest(payload, length);
            break;
        case WStype_FRAGMENT_FIN:
            ingest(payload, length);
            endLine();
            break;
        default:
            break;
    }
}

static void openSocket()
{
    Serial.printf("[fluidnc] %s -> ws://%s:%u/%s\n", settings.fluidncHost, ip.toString().c_str(), wsPort,
                  portGuessed ? " (port guessed)" : "");
    ws.begin(ip.toString().c_str(), wsPort, "/?independent_session=1");
    ws.onEvent(onWsEvent);
    ws.setReconnectInterval(3000);
    wsBegun = true;
    wsBeganAt = millis();
}

static void watchTask(void *)
{
    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(10));
        bool wanted = settings.follow && settings.fluidncHost[0] && WiFi.status() == WL_CONNECTED;

        if (hostChanged || (!wanted && wsBegun))
        {
            hostChanged = false;
            if (wsBegun) ws.disconnect();
            wsBegun = false;
            lastResolveTry = 0;
            xSemaphoreTake(stMutex, portMAX_DELAY);
            st = FluidncState();
            xSemaphoreGive(stMutex);
        }
        if (!wanted) continue;

        if (!wsBegun)
        {
            if (millis() - lastResolveTry < 5000) continue;
            lastResolveTry = millis();
            if (!resolveHost())
            {
                Serial.printf("[fluidnc] can't find %s\n", settings.fluidncHost);
                continue;
            }
            uint16_t port = probeWsPort();
            portGuessed = port == 0;
            wsPort = port ? port : httpPort;
            openSocket();
            continue;
        }

        ws.loop();

        bool connected = fluidncWatchState().connected;
        // Unknown firmware: if the guessed port doesn't open, try the other one.
        if (portGuessed && !connected && millis() - wsBeganAt > 10000)
        {
            wsPort = wsPort == 81 ? httpPort : 81;
            ws.disconnect();
            openSocket();
            continue;
        }
        // Ask now and then in case auto-reporting isn't on.
        if (connected && millis() - lastReportAt > 1500 && millis() - lastPollAt > 1000)
        {
            lastPollAt = millis();
            ws.sendTXT("?");
        }
        // The plotter vanished mid-job: don't record an empty bed forever.
        if (recordingJob && lostSince && millis() - lostSince > LOST_GIVE_UP_MS)
        {
            timelapseStop("plotter lost");
            recordingJob = false;
            lostSince = 0;
        }
    }
}

void fluidncWatchBegin()
{
    stMutex = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(watchTask, "fluidnc", 6144, nullptr, 3, nullptr, 0);
}
