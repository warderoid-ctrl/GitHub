// terraLink firmware: Wi-Fi on one side, an AxiDraw / NextDraw on the other.
//
//   terraDial / terraForge  --Wi-Fi-->  [ FluidNC lookalike | planner | EBB ]  --USB-->  plotter
//
// Tasks:
//   motion (core 1)   runs tl::Machine::step(): blocking serial to the EBB
//   loop() (core 1)   HTTP, WebSocket, and sending what the machine says
//   usb_* (core 0)    the USB host library and the EBB's serial endpoints
#include <Arduino.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Update.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "machine.h"
#include "page.h"
#include "settings.h"
#include "usb_ebb.h"

#define TERRALINK_VERSION "0.1.0"
// What clients are told this is. terraDial and terraForge both read the
// major version (3: WebSocket on its own port, 81) and the Sync: port.
#define FLUIDNC_LOOKALIKE "FluidNC v3.9.9 (terraLink " TERRALINK_VERSION ")"

namespace
{
    // ------------------------------------------------------------ the Hal
    struct OutMsg { int8_t client; char *text; };
    QueueHandle_t outQueue;
    SemaphoreHandle_t inboxMutex;
    File jobFile;
    uint32_t jobRead = 0;

    struct EspHal : tl::Hal
    {
        uint32_t millis() override { return ::millis(); }
        void sleepMs(uint32_t ms) override { vTaskDelay(pdMS_TO_TICKS(ms)); }
        bool ebbPresent() override { return UsbEbb::present(); }
        bool ebbWrite(const char *d, size_t n) override { return UsbEbb::write(d, n); }
        int ebbRead(char *b, size_t max, uint32_t t) override { return UsbEbb::read(b, max, t); }

        bool jobOpen(const char *path, uint32_t &size) override
        {
            if (jobFile) jobFile.close();
            jobFile = LittleFS.open(path, "r");
            if (!jobFile || jobFile.isDirectory())
            {
                if (jobFile) jobFile.close();
                return false;
            }
            size = jobFile.size();
            jobRead = 0;
            return true;
        }
        int jobReadLine(char *buf, size_t max) override
        {
            if (!jobFile || !jobFile.available()) return -1;
            size_t n = 0;
            while (jobFile.available())
            {
                int c = jobFile.read();
                jobRead++;
                if (c == '\n') break;
                if (c != '\r' && n < max - 1) buf[n++] = (char)c;
            }
            buf[n] = '\0';
            return (int)n;
        }
        uint32_t jobPos() override { return jobRead; }
        void jobClose() override { if (jobFile) jobFile.close(); }
        bool fileDelete(const char *path) override { return LittleFS.remove(path) || LittleFS.rmdir(path); }

        void emit(int client, const char *line) override
        {
            OutMsg m{(int8_t)client, strdup(line)};
            if (!m.text) return;
            if (client < 0) Serial.printf("[machine] %s\n", line);
            if (xQueueSend(outQueue, &m, 0) != pdTRUE) free(m.text);
        }
        void lock() override { xSemaphoreTake(inboxMutex, portMAX_DELAY); }
        void unlock() override { xSemaphoreGive(inboxMutex); }
    };

    EspHal hal;
    tl::Machine machine(hal, settings.machine);
    WebServer http(80);
    WebSocketsServer ws(81);
    bool apMode = false;

    // ------------------------------------------------------------ WebSocket
    struct LineBuf { char text[tl::Machine::LINE_LEN]; size_t len; };
    LineBuf wsLines[tl::Machine::MAX_CLIENTS];

    // Bytes in, FluidNC's way: realtime characters act at once and never
    // reach the line; everything else gathers until a newline.
    void feed(int client, const uint8_t *data, size_t len)
    {
        LineBuf &lb = wsLines[client];
        for (size_t i = 0; i < len; i++)
        {
            uint8_t c = data[i];
            if (c == 0x18 || c >= 0x80)
            {
                machine.realtime(client, c);
                if (c == 0x18) lb.len = 0;
            }
            else if (lb.len == 0 && (c == '?' || c == '!' || c == '~')) machine.realtime(client, c);
            else if (c == '\n' || c == '\r')
            {
                if (!lb.len) continue;
                lb.text[lb.len] = '\0';
                lb.len = 0;
                if (!machine.submitLine(client, lb.text)) hal.emit(client, "error:8");
            }
            else if (lb.len < sizeof(lb.text) - 1) lb.text[lb.len++] = (char)c;
        }
    }

    void wsEvent(uint8_t num, WStype_t type, uint8_t *payload, size_t length)
    {
        if (num >= tl::Machine::MAX_CLIENTS) return;
        switch (type)
        {
            case WStype_CONNECTED:
                wsLines[num].len = 0;
                machine.clientOpened(num);
                Serial.printf("[ws] client %u connected\n", num);
                break;
            case WStype_DISCONNECTED:
                machine.clientClosed(num);
                Serial.printf("[ws] client %u gone\n", num);
                break;
            case WStype_TEXT:
            case WStype_BIN:
            case WStype_FRAGMENT_TEXT_START:
            case WStype_FRAGMENT_BIN_START:
            case WStype_FRAGMENT:
            case WStype_FRAGMENT_FIN:
                feed(num, payload, length);
                break;
            default: break;
        }
    }

    void drainOutput()
    {
        OutMsg m;
        for (int i = 0; i < 40 && xQueueReceive(outQueue, &m, 0) == pdTRUE; i++)
        {
            String s = String(m.text) + "\n";
            if (m.client < 0) ws.broadcastTXT(s);
            else ws.sendTXT((uint8_t)m.client, s);
            free(m.text);
        }
    }

    // ------------------------------------------------------------ files
    String cleanPath(String p)
    {
        if (!p.startsWith("/")) p = "/" + p;
        while (p.indexOf("//") >= 0) p.replace("//", "/");
        while (p.length() > 1 && p.endsWith("/")) p.remove(p.length() - 1);
        if (p.indexOf("..") >= 0) p = "/";
        return p;
    }

    String jsonEscape(const String &s)
    {
        String o;
        for (size_t i = 0; i < s.length(); i++)
        {
            char c = s[i];
            if (c == '"' || c == '\\') o += '\\';
            if ((uint8_t)c >= 0x20) o += c;
        }
        return o;
    }

    // The JSON FluidNC's GET /upload returns. A folder has size -1.
    String listJson(const String &dir, const char *status)
    {
        String json = "{\"files\":[";
        File d = LittleFS.open(dir);
        bool first = true;
        if (d && d.isDirectory())
        {
            for (File f = d.openNextFile(); f; f = d.openNextFile())
            {
                String name = f.name();
                if (name.startsWith(".")) continue;
                if (!first) json += ",";
                first = false;
                json += "{\"name\":\"" + jsonEscape(name) + "\",\"shortname\":\"" + jsonEscape(name) + "\",\"size\":\"" +
                        (f.isDirectory() ? String(-1) : String((uint32_t)f.size())) + "\",\"datetime\":\"\"}";
            }
        }
        size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
        json += "],\"path\":\"" + jsonEscape(dir) + "\",\"total\":\"" + String(total / 1024) + " KB\",\"used\":\"" +
                String(used / 1024) + " KB\",\"occupation\":\"" + String(total ? used * 100 / total : 0) + "\",\"status\":\"" +
                status + "\"}";
        return json;
    }

    void makeParents(const String &path)
    {
        for (int i = path.indexOf('/', 1); i > 0; i = path.indexOf('/', i + 1)) LittleFS.mkdir(path.substring(0, i));
    }

    const char *UPLOAD_TMP = "/.upload.tmp";
    File uploadFile;
    String uploadName;
    bool uploadOk = false;

    void handleUploadData()
    {
        HTTPUpload &up = http.upload();
        if (up.status == UPLOAD_FILE_START)
        {
            uploadName = up.filename;
            uploadFile = LittleFS.open(UPLOAD_TMP, "w");
            uploadOk = (bool)uploadFile;
        }
        else if (up.status == UPLOAD_FILE_WRITE)
        {
            if (uploadOk && uploadFile.write(up.buf, up.currentSize) != up.currentSize) uploadOk = false;
        }
        else if (up.status == UPLOAD_FILE_END)
        {
            if (uploadFile) uploadFile.close();
        }
        else
        {
            if (uploadFile) uploadFile.close();
            uploadOk = false;
        }
    }

    void handleUploadDone()
    {
        String dir = cleanPath(http.arg("path"));
        // The field naming the file may carry its whole path.
        String full = uploadName.startsWith("/") ? cleanPath(uploadName) : cleanPath(dir + "/" + uploadName);
        const char *status = "Ok";
        if (!uploadOk || !uploadName.length())
        {
            LittleFS.remove(UPLOAD_TMP);
            status = "Upload failed (storage full?)";
        }
        else
        {
            makeParents(full);
            LittleFS.remove(full);
            if (!LittleFS.rename(UPLOAD_TMP, full)) status = "Upload failed";
        }
        uploadOk = false;
        http.send(strcmp(status, "Ok") ? 500 : 200, "application/json", listJson(dir, status));
    }

    void handleUploadGet()
    {
        String dir = cleanPath(http.arg("path"));
        String action = http.arg("action"), name = http.arg("filename");
        const char *status = "Ok";
        if (action == "delete" && name.length())
        {
            if (!LittleFS.remove(cleanPath(dir + "/" + name))) status = "Delete failed";
        }
        else if (action == "deletedir" && name.length())
        {
            if (!LittleFS.rmdir(cleanPath(dir + "/" + name))) status = "Folder not empty";
        }
        else if (action == "createdir" && name.length())
        {
            if (!LittleFS.mkdir(cleanPath(dir + "/" + name))) status = "Create failed";
        }
        http.send(200, "application/json", listJson(dir, status));
    }

    // GET or DELETE /sd/<path>: download or remove a stored job.
    bool handleSdPath()
    {
        String uri = http.uri();
        if (!uri.startsWith("/sd/") && !uri.startsWith("/localfs/")) return false;
        String path = cleanPath(WebServer::urlDecode(uri.substring(uri.indexOf('/', 1))));
        if (http.method() == HTTP_DELETE)
        {
            bool ok = LittleFS.remove(path) || LittleFS.rmdir(path);
            http.send(ok ? 204 : 404, "text/plain", "");
            return true;
        }
        File f = LittleFS.open(path, "r");
        if (!f || f.isDirectory())
        {
            http.send(404, "text/plain", "Not found");
            return true;
        }
        http.streamFile(f, "application/octet-stream");
        f.close();
        return true;
    }

    // ------------------------------------------------------------ commands
    void handleCommand()
    {
        String cmd = http.hasArg("commandText") ? http.arg("commandText") : http.arg("plain");
        if (cmd.indexOf("[ESP800]") >= 0)
        {
            // The ESP3D "who are you" both clients probe with.
            String s = "FW version: " FLUIDNC_LOOKALIKE " # FW target:grbl-embedded # FW HW:Direct SD # primary sd:/sd"
                       " # secondary sd:none # authentication:no # webcommunication: Sync: 81 # hostname:";
            s += settings.host;
            s += " # axis:3\n";
            http.send(200, "text/plain", s);
            return;
        }
        if (cmd.startsWith("[ESP"))
        {
            http.send(200, "text/plain", "ok\n");
            return;
        }
        if (cmd.length() == 1 && ((uint8_t)cmd[0] == 0x18 || (uint8_t)cmd[0] >= 0x80 || cmd[0] == '!' || cmd[0] == '~'))
            machine.realtime(-1, (uint8_t)cmd[0]);
        else if (cmd.length())
        {
            // Several lines may come in one request.
            int start = 0;
            while (start < (int)cmd.length())
            {
                int nl = cmd.indexOf('\n', start);
                if (nl < 0) nl = cmd.length();
                String line = cmd.substring(start, nl);
                line.trim();
                if (line.length()) machine.submitLine(-1, line.c_str());
                start = nl + 1;
            }
        }
        http.send(200, "text/plain", "ok\n");
    }

    // ------------------------------------------------------------ setup API
    bool restartPending = false;
    uint32_t restartAt = 0;

    void handleConfigPost()
    {
        tl::Config &m = settings.machine;
        auto num = [&](const char *k, float cur, float lo, float hi) {
            if (!http.hasArg(k) || !http.arg(k).length()) return cur;
            float v = http.arg(k).toFloat();
            return v < lo ? lo : (v > hi ? hi : v);
        };
        m.stepsPerMm = num("spm", m.stepsPerMm, 1, 2000);
        m.travelX = num("tx", m.travelX, 10, 3000);
        m.travelY = num("ty", m.travelY, 10, 3000);
        if (http.hasArg("flipy")) m.flipY = http.arg("flipy").toInt() != 0;
        // 220 mm/s is where both motors reach the EBB's 25 kHz step limit.
        m.speedDown = num("vdown", m.speedDown, 1, 220);
        m.speedUp = num("vup", m.speedUp, 1, 220);
        m.accelDown = num("adown", m.accelDown, 50, 5000);
        m.accelUp = num("aup", m.accelUp, 50, 5000);
        m.cornering = num("corner", m.cornering, 0.005f, 1);
        m.servoType = (uint8_t)num("servo", m.servoType, 0, 1);
        m.penUpPct = num("penup", m.penUpPct, 0, 100);
        m.penDownPct = num("pendown", m.penDownPct, 0, 100);
        m.penRateUpPct = num("rateup", m.penRateUpPct, 1, 100);
        m.penRateDownPct = num("ratedown", m.penRateDownPct, 1, 100);
        m.penSettleMs = (uint16_t)num("settle", m.penSettleMs, 0, 2000);
        m.penUpZ = num("penz", m.penUpZ, 0.5f, 50);
        if (http.hasArg("model")) strlcpy(settings.model, http.arg("model").c_str(), sizeof(settings.model));

        bool wifiChanged = false;
        if (http.hasArg("ssid") && http.arg("ssid") != settings.ssid)
        {
            strlcpy(settings.ssid, http.arg("ssid").c_str(), sizeof(settings.ssid));
            wifiChanged = true;
        }
        if (http.hasArg("pass") && http.arg("pass").length())
        {
            strlcpy(settings.pass, http.arg("pass").c_str(), sizeof(settings.pass));
            wifiChanged = true;
        }
        if (http.hasArg("host") && http.arg("host").length() && http.arg("host") != settings.host)
        {
            strlcpy(settings.host, http.arg("host").c_str(), sizeof(settings.host));
            wifiChanged = true;
        }
        settings.save();
        machine.configChanged();
        if (wifiChanged)
        {
            restartPending = true;
            restartAt = millis() + 1500;
            http.send(200, "text/plain", "Saved. Restarting to join Wi-Fi…");
        }
        else http.send(200, "text/plain", "Saved.");
    }

    void handleStatus()
    {
        char b[360];
        snprintf(b, sizeof(b),
                 "{\"plotter\":%s,\"state\":\"%s\",\"ebb\":\"%s\",\"usb\":\"%s\",\"ip\":\"%s\",\"ap\":%s,\"version\":\"" TERRALINK_VERSION "\"}",
                 machine.plotterReady() ? "true" : "false", machine.stateName(), machine.ebbVersion(), UsbEbb::deviceId(),
                 (apMode ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str(), apMode ? "true" : "false");
        http.send(200, "application/json", b);
    }

    void handleUpdateData()
    {
        HTTPUpload &up = http.upload();
        if (up.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
        else if (up.status == UPLOAD_FILE_WRITE) Update.write(up.buf, up.currentSize);
        else if (up.status == UPLOAD_FILE_END) Update.end(true);
        else Update.abort();
    }

    // /upload is shared with firmware updates on /update, so the upload
    // callback has to tell them apart by where the request went.
    void routeUploadData()
    {
        if (http.uri() == "/update") handleUpdateData();
        else handleUploadData();
    }

    void startWeb()
    {
        http.enableCORS(true);
        http.on("/", HTTP_GET, []() { http.send_P(200, "text/html", SETUP_PAGE); });
        http.on("/command", HTTP_ANY, handleCommand);
        http.on("/upload", HTTP_GET, handleUploadGet);
        http.on("/upload", HTTP_POST, handleUploadDone, routeUploadData);
        http.on("/api/config", HTTP_GET, []() { http.send(200, "application/json", settings.toJson()); });
        http.on("/api/config", HTTP_POST, handleConfigPost);
        http.on("/api/status", HTTP_GET, handleStatus);
        http.on("/api/pen", HTTP_POST, []() {
            machine.testPen(http.arg("up").toInt() != 0);
            http.send(200, "text/plain", "ok");
        });
        http.on("/update", HTTP_POST, []() {
            bool ok = !Update.hasError();
            http.send(ok ? 200 : 500, "text/plain", ok ? "Updated. Restarting…" : "Update failed.");
            if (ok)
            {
                restartPending = true;
                restartAt = millis() + 1500;
            }
        }, routeUploadData);
        http.onNotFound([]() {
            if (http.method() == HTTP_OPTIONS) { http.send(204); return; }
            if (!handleSdPath()) http.send(404, "text/plain", "Not found");
        });
        http.begin();
        ws.begin();
        ws.onEvent(wsEvent);
    }

    // ------------------------------------------------------------ Wi-Fi
    void startWifi()
    {
        WiFi.persistent(false);
        WiFi.setHostname(settings.host);
        if (settings.ssid[0])
        {
            WiFi.mode(WIFI_STA);
            WiFi.setSleep(false); // a pendant wants its jog to land now, not at the next beacon
            WiFi.begin(settings.ssid, settings.pass);
            Serial.printf("[wifi] joining %s", settings.ssid);
            uint32_t start = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - start < 20000)
            {
                delay(250);
                Serial.print(".");
            }
            Serial.println();
        }
        if (WiFi.status() != WL_CONNECTED)
        {
            // No network (yet): be one. The setup page is at 192.168.4.1,
            // and a terraDial can join this directly with no router at all.
            apMode = true;
            char name[24];
            snprintf(name, sizeof(name), "terraLink-%04X", (unsigned)(ESP.getEfuseMac() >> 32) & 0xFFFF);
            WiFi.mode(WIFI_AP);
            WiFi.softAP(name);
            Serial.printf("[wifi] hotspot %s, setup at http://%s/\n", name, WiFi.softAPIP().toString().c_str());
        }
        else Serial.printf("[wifi] http://%s.local/  (%s)\n", settings.host, WiFi.localIP().toString().c_str());

        if (MDNS.begin(settings.host))
        {
            MDNS.addService("http", "tcp", 80);
            MDNS.addService("ws", "tcp", 81);
        }
    }

    // ------------------------------------------------------------ status light
    void statusLight()
    {
#ifdef RGB_BUILTIN
        static uint32_t last = 0;
        if (millis() - last < 100) return;
        last = millis();
        const char *s = machine.stateName();
        uint8_t breathe = (uint8_t)(8 + 20 * (0.5f + 0.5f * sinf(millis() / 600.0f)));
        if (!machine.plotterReady()) rgbLedWrite(RGB_BUILTIN, 24, 0, 0);            // red: no plotter
        else if (s[0] == 'A') rgbLedWrite(RGB_BUILTIN, 24, 8, 0);                   // amber: alarm (no motor power)
        else if (s[0] == 'I') rgbLedWrite(RGB_BUILTIN, 0, apMode ? 0 : 20, apMode ? 24 : 0); // green ready, blue in hotspot mode
        else rgbLedWrite(RGB_BUILTIN, breathe, breathe, breathe);                   // white: moving
#endif
    }

    void motionTask(void *)
    {
        for (;;)
            if (!machine.step()) vTaskDelay(1);
    }
}

void setup()
{
    Serial.begin(115200);
    Serial.println("\nterraLink " TERRALINK_VERSION);
    outQueue = xQueueCreate(96, sizeof(OutMsg));
    inboxMutex = xSemaphoreCreateMutex();
    settings.load();
    if (!LittleFS.begin(true)) Serial.println("[fs] no storage for jobs");

    UsbEbb::begin();
    xTaskCreatePinnedToCore(motionTask, "motion", 12288, nullptr, 3, nullptr, 1);
    startWifi();
    startWeb();
}

void loop()
{
    http.handleClient();
    ws.loop();
    drainOutput();
    statusLight();
    if (restartPending && (int32_t)(millis() - restartAt) > 0) ESP.restart();
    // Lost the network: keep trying in the background (the hotspot isn't
    // brought up mid-session, where it would strand a running plot).
    static uint32_t lastTry = 0;
    if (!apMode && WiFi.status() != WL_CONNECTED && millis() - lastTry > 10000)
    {
        lastTry = millis();
        WiFi.reconnect();
    }
    delay(1);
}
