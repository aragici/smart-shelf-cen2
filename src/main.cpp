#include "shelf_core.h"
#include "event_queue.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <time.h>

const char* WIFI_SSID = "WIFI_ADIN";
const char* WIFI_PASS = "WIFI_SIFREN";
const char* API_URL   = "http://192.168.1.100:5001/api/v1/events";
const char* DEVICE_ID = "shelf-01";

constexpr uint32_t SAMPLE_INTERVAL_MS = 100;
constexpr uint32_t FLUSH_INTERVAL_MS  = 2000;

SmartShelfCore* shelfCore = nullptr;
EventQueueFS eventQueue;

uint32_t lastSampleMs = 0;
uint32_t lastFlushMs  = 0;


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

bool sendEventToApi(const QueuedEvent& item) {
    if (WiFi.status() != WL_CONNECTED) return false;

    char jsonBuf[320];
    SmartShelfCore::toJson(item.event, item.device_ts, jsonBuf, sizeof(jsonBuf));

    WiFiClient client;
    HTTPClient http;
    if (!http.begin(client, API_URL)) return false;

    http.setTimeout(3000);
    http.addHeader("Content-Type", "application/json");
    int httpCode = http.POST(reinterpret_cast<uint8_t*>(jsonBuf), std::strlen(jsonBuf));
    http.end();

    Serial.printf("[HTTP] event_id=%s -> code=%d\n", item.event.event_id, httpCode);

    return (httpCode >= 200 && httpCode < 300);
}

void flushQueueOnce() {
    if (WiFi.status() != WL_CONNECTED || eventQueue.size() == 0) return;

    QueuedEvent oldest{};
    if (eventQueue.peekOldest(oldest)) {
        if (sendEventToApi(oldest)) {
            eventQueue.popOldest();
            Serial.printf("[QUEUE] Sent & popped. Remaining: %u\n", eventQueue.size());
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(200);

    randomSeed(ESP.getChipId() ^ micros());
    char bootId[16];
    std::snprintf(bootId, sizeof(bootId), "b%06lx", (unsigned long)random(0xFFFFFF));

    shelfCore = new SmartShelfCore(DEVICE_ID, bootId);

    if (!eventQueue.begin()) {
        Serial.println("[ERR] LittleFS baslatilamadi!");
    } else {
        Serial.printf("[FS] LittleFS hazir. Bekleyen olay: %u\n", eventQueue.size());
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    Serial.printf("[BOOT] device_id=%s boot_id=%s\n", DEVICE_ID, bootId);
}

void loop() {
    uint32_t nowMs = millis();

    if (nowMs - lastSampleMs >= SAMPLE_INTERVAL_MS) {
        lastSampleMs = nowMs;
        float wNet = readNetWeightGrams();

        StockEvent ev{};
        if (shelfCore->feedWeightSample(wNet, nowMs, ev)) {
            char tsBuf[28];
            getUtcTimestampIfSynced(tsBuf, sizeof(tsBuf));

            if (eventQueue.push(ev, tsBuf)) {
                Serial.printf("[EVENT] %s | dw=%.2fg dn=%d status=%s (queue=%u)\n",
                              ev.event_id, ev.delta_weight_g, ev.delta_count,
                              ev.status, eventQueue.size());
            } else {
                Serial.println("[ERR] Olay LittleFS kuyruguna yazilamadi!");
            }
        }
    }

    if (nowMs - lastFlushMs >= FLUSH_INTERVAL_MS) {
        lastFlushMs = nowMs;
        flushQueueOnce();
    }
}