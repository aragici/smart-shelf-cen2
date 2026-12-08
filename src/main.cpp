#include "shelf_core.h"
#include "event_queue.h"
#include "api_client.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <time.h>

const char* WIFI_SSID = "WIFI_ADIN";
const char* WIFI_PASS = "WIFI_SIFREN";
const char* DEVICE_ID = "shelf-01";

IPAddress API_IP(192, 168, 1, 100);
constexpr uint16_t API_PORT = 5001;

constexpr uint32_t SAMPLE_INTERVAL_MS = 100;
constexpr uint32_t FLUSH_INTERVAL_MS = 2000;

SmartShelfCore* shelfCore = nullptr;
EventQueueFS eventQueue;
ApiClient apiClient;

uint32_t lastSampleMs = 0;
uint32_t lastFlushMs = 0;

char inFlightEventId[56]{};

float readNetWeightGrams() {
    return 200.0f;
}

void getUtcTimestampIfSynced(char* outBuf, size_t bufSize) {
    time_t now = time(nullptr);

    if (now > 1700000000) {
        struct tm tmUtc{};
        gmtime_r(&now, &tmUtc);
        strftime(outBuf, bufSize, "%Y-%m-%dT%H:%M:%SZ", &tmUtc);
    } else {
        outBuf[0] = '\0';
    }
}

void processSensor() {
    uint32_t nowMs = millis();

    if (nowMs - lastSampleMs < SAMPLE_INTERVAL_MS) return;

    lastSampleMs = nowMs;

    float wNet = readNetWeightGrams();

    StockEvent ev{};

    if (shelfCore->feedWeightSample(wNet, nowMs, ev)) {
        char tsBuf[28];
        getUtcTimestampIfSynced(tsBuf, sizeof(tsBuf));

        if (eventQueue.push(ev, tsBuf)) {
            Serial.printf(
                "[EVENT] %s | dw=%.2fg dn=%d status=%s (queue=%u)\n",
                ev.event_id, ev.delta_weight_g, ev.delta_count,
                ev.status, eventQueue.size()
            );
        } else {
            Serial.println("[ERR] Queue write failed");
        }
    }
}

void processNetwork() {
    apiClient.poll();

    int httpCode = 0;

    if (apiClient.takeResult(httpCode)) {

        if (httpCode == 200 || httpCode == 201) {
            QueuedEvent oldest{};

            if (eventQueue.peekOldest(oldest) &&
                std::strcmp(oldest.event.event_id,
                            inFlightEventId) == 0) {

                if (eventQueue.popOldest()) {
                    Serial.printf(
                        "[QUEUE] Sent & popped. Remaining: %u\n",
                        eventQueue.size()
                    );
                } else {
                    Serial.println("[ERR] Queue pop failed");
                }
            } else {
                Serial.println("[WARN] Queue head changed");
            }

        } else {
            Serial.printf(
                "[API] Failed (%d). Event retained for retry\n",
                httpCode
            );
        }

        inFlightEventId[0] = '\0';
    }

    if (WiFi.status() != WL_CONNECTED) return;
    if (eventQueue.size() == 0) return;
    if (!apiClient.ready()) return;

    uint32_t nowMs = millis();

    if (nowMs - lastFlushMs < FLUSH_INTERVAL_MS) return;

    lastFlushMs = nowMs;

    QueuedEvent oldest{};

    if (eventQueue.peekOldest(oldest)) {
        char jsonBuf[320];

        SmartShelfCore::toJson(
            oldest.event,
            oldest.device_ts,
            jsonBuf,
            sizeof(jsonBuf)
        );

        if (apiClient.connectToServer(
                API_IP, API_PORT, jsonBuf)) {

            std::strncpy(
                inFlightEventId,
                oldest.event.event_id,
                sizeof(inFlightEventId) - 1
            );

            inFlightEventId[sizeof(inFlightEventId) - 1] = '\0';

            Serial.printf(
                "[API] Sending %s\n",
                inFlightEventId
            );
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);

    apiClient.begin();

    randomSeed(ESP.getChipId() ^ micros());

    char bootId[16];

    std::snprintf(
        bootId, sizeof(bootId),
        "b%06lx",
        (unsigned long)random(0xFFFFFF)
    );

    shelfCore = new SmartShelfCore(DEVICE_ID, bootId);

    if (!eventQueue.begin()) {
        Serial.println("[ERR] LittleFS initialization failed");
    } else {
        Serial.printf(
            "[FS] LittleFS ready. Pending events: %u\n",
            eventQueue.size()
        );
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    Serial.printf(
        "[BOOT] device_id=%s boot_id=%s\n",
        DEVICE_ID, bootId
    );
}

void loop() {
    processSensor();
    processNetwork();
}