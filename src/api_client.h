#ifndef API_CLIENT_H
#define API_CLIENT_H

#include <Arduino.h>
#include <ESPAsyncTCP.h>
#include <cstdio>
#include <cstring>

class ApiClient {
public:
    static constexpr uint32_t TIMEOUT_MS = 3000;
    static constexpr uint32_t RETRY_MS = 10000;

    void begin() {
      client_.onConnect([this](void*, AsyncClient* client) {
    connectionEstablished_ = true;

    if (!busy_ || millis() - startedAt_ >= TIMEOUT_MS) {
        transportEnded_ = true;
        return;
    }

    size_t written = client->write(request_, requestLen_);

    if (written != requestLen_) {
        transportEnded_ = true;
    }
});

        client_.onData([this](void*, AsyncClient*, void* data, size_t len) {
            if (!busy_ || statusLineDone_) return;

            const char* bytes = static_cast<const char*>(data);

            for (size_t i = 0; i < len; i++) {
                if (bytes[i] == '\n') {
                    statusLine_[statusLen_] = '\0';
                    statusLineDone_ = true;

                    int code = 0;

                    if (std::sscanf(statusLine_,
                                    "HTTP/%*d.%*d %d", &code) == 1
                        && code >= 200 && code <= 599) {
                        httpCode_ = code;
                    }
                    break;
                }

                if (statusLen_ >= sizeof(statusLine_) - 1) {
                    statusLineDone_ = true;
                    break;
                }

                statusLine_[statusLen_++] = bytes[i];
            }
        });

        client_.onDisconnect([this](void*, AsyncClient*) {
            transportEnded_ = true;
        });

        client_.onError([this](void*, AsyncClient*, int8_t) {
            transportEnded_ = true;
        });
    }

    bool ready() {
        if (busy_ || resultReady_) return false;

        if (client_.connected() || client_.connecting())
            return false;

        if (retryActive_ && millis() - failedAt_ < RETRY_MS)
            return false;

        return true;
    }

    bool connectToServer(IPAddress ip, uint16_t port, const char* json) {
        if (!ready()) return false;

        int len = std::snprintf(
            request_, sizeof(request_),
            "POST /api/v1/events HTTP/1.1\r\n"
            "Host: %s:%u\r\n"
            "Content-Type: application/json\r\n"
            "Content-Length: %u\r\n"
            "Connection: close\r\n"
            "\r\n"
            "%s",
            ip.toString().c_str(),
            static_cast<unsigned>(port),
            static_cast<unsigned>(std::strlen(json)),
            json
        );

        if (len < 0 || len >= static_cast<int>(sizeof(request_))) {
            scheduleRetry();
            return false;
        }

        requestLen_ = static_cast<size_t>(len);

        httpCode_ = 0;
        statusLen_ = 0;
        statusLineDone_ = false;
        transportEnded_ = false;
        connectionEstablished_ = false;
        retryActive_ = false;

        startedAt_ = millis();
        busy_ = true;

        if (!client_.connect(ip, port)) {
            busy_ = false;
            scheduleRetry();
            return false;
        }

        return true;
    }

   void poll() {
    if (!busy_) return;

    if (statusLineDone_ || transportEnded_) {
        finish(httpCode_);
    } else if (connectionEstablished_ &&
               millis() - startedAt_ >= TIMEOUT_MS) {
        Serial.println("[API] Timeout");
        finish(0);
    }
}

    bool takeResult(int& code) {
        if (!resultReady_) return false;

        code = httpCode_;
        resultReady_ = false;
        return true;
    }

private:
    AsyncClient client_;
    bool connectionEstablished_ = false;
    char request_[640]{};
    size_t requestLen_ = 0;

    char statusLine_[128]{};
    size_t statusLen_ = 0;
    bool statusLineDone_ = false;

    int httpCode_ = 0;

    bool busy_ = false;
    bool transportEnded_ = false;
    bool resultReady_ = false;
    bool retryActive_ = false;

    uint32_t startedAt_ = 0;
    uint32_t failedAt_ = 0;

    void scheduleRetry() {
        failedAt_ = millis();
        retryActive_ = true;
    }

    void finish(int code) {
        client_.close(true);

        busy_ = false;
        httpCode_ = code;
        resultReady_ = true;

        if (code != 200 && code != 201) {
            scheduleRetry();
        } else {
            retryActive_ = false;
        }

        Serial.printf("[API] Result: %d\n", code);
    }
};

#endif