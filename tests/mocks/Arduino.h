#ifndef MOCK_ARDUINO_H
#define MOCK_ARDUINO_H

#include <cstdint>
#include <cstdio>
#include <string>

inline uint32_t mockMillis = 0;

inline uint32_t millis() {
    return mockMillis;
}

class IPAddress {
public:
    IPAddress(int a, int b, int c, int d) {
        address_ = std::to_string(a) + "." +
                   std::to_string(b) + "." +
                   std::to_string(c) + "." +
                   std::to_string(d);
    }

    std::string toString() const {
        return address_;
    }

private:
    std::string address_;
};

class MockSerial {
public:
    void println(const char* text) {
        std::printf("%s\n", text);
    }

    template<typename... Args>
    void printf(const char* format, Args... args) {
        std::printf(format, args...);
    }
};

inline MockSerial Serial;

#endif