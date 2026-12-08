#ifndef MOCK_ESP_ASYNC_TCP_H
#define MOCK_ESP_ASYNC_TCP_H

#include "Arduino.h"
#include <functional>
#include <cstring>

class AsyncClient {
public:
    inline static AsyncClient* instance = nullptr;

    AsyncClient() {
        instance = this;
    }

    void onConnect(
        std::function<void(void*, AsyncClient*)> cb) {
        connectCb_ = cb;
    }

    void onDisconnect(
        std::function<void(void*, AsyncClient*)> cb) {
        disconnectCb_ = cb;
    }

    void onError(
        std::function<void(void*, AsyncClient*, int8_t)> cb) {
        errorCb_ = cb;
    }

    void onData(
        std::function<void(void*, AsyncClient*, void*, size_t)> cb) {
        dataCb_ = cb;
    }

    bool connect(IPAddress, uint16_t) {
        connecting_ = true;
        return true;
    }

    bool connected() {
        return connected_;
    }

    bool connecting() {
        return connecting_;
    }

    size_t write(const char* data, size_t len) {
        lastRequest.assign(data, len);
        return len;
    }

    void close(bool) {
        connected_ = false;
        connecting_ = false;

        if (disconnectCb_)
            disconnectCb_(nullptr, this);
    }

    void simulateConnect() {
        connecting_ = false;
        connected_ = true;

        if (connectCb_)
            connectCb_(nullptr, this);
    }

    void simulateResponse(const char* response) {
        if (connected_ && dataCb_) {
            std::string buffer(response);

            dataCb_(nullptr, this,
                    buffer.data(), buffer.size());
        }
    }

    void simulateError(int8_t error) {
        connecting_ = false;
        connected_ = false;

        if (errorCb_)
            errorCb_(nullptr, this, error);
    }

    std::string lastRequest;

private:
    bool connected_ = false;
    bool connecting_ = false;

    std::function<void(void*, AsyncClient*)> connectCb_;
    std::function<void(void*, AsyncClient*)> disconnectCb_;
    std::function<void(void*, AsyncClient*, int8_t)> errorCb_;
    std::function<void(void*, AsyncClient*, void*, size_t)> dataCb_;
};

#endif