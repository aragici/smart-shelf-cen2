#ifndef EVENT_QUEUE_H
#define EVENT_QUEUE_H

#include "shelf_core.h"
#include <LittleFS.h>

struct QueuedEvent {
    StockEvent event;
    char device_ts[28]; // UTC ISO-8601 veya bos ("") -> JSON'da null gider
};

struct QueueMeta {
    uint16_t head;
    uint16_t count;
    bool overflowed;
};

class EventQueueFS {
public:
    static constexpr uint16_t MAX_EVENTS = 500;
    static constexpr const char* DATA_PATH = "/events.bin";
    static constexpr const char* META_PATH = "/events_meta.bin";

    bool begin() {
        if (!LittleFS.begin()) {
            return false;
        }
        if (LittleFS.exists(META_PATH)) {
            File f = LittleFS.open(META_PATH, "r");
            if (f && f.size() == sizeof(QueueMeta)) {
                f.read(reinterpret_cast<uint8_t*>(&meta_), sizeof(QueueMeta));
                f.close();
                if (meta_.head < MAX_EVENTS && meta_.count <= MAX_EVENTS) {
                    return true;
                }
            }
            if (f) f.close();
        }
        meta_ = {0, 0, false};
        return saveMeta();
    }

    bool push(const StockEvent& ev, const char* deviceTsIsoOrEmpty) {
        QueuedEvent item{};
        item.event = ev;
        if (deviceTsIsoOrEmpty && deviceTsIsoOrEmpty[0] != '\0') {
            std::strncpy(item.device_ts, deviceTsIsoOrEmpty, sizeof(item.device_ts) - 1);
            item.device_ts[sizeof(item.device_ts) - 1] = '\0';
        } else {
            item.device_ts[0] = '\0';
        }

        uint16_t writeSlot;
        if (meta_.count == MAX_EVENTS) {
            // Tampon dolu: en eskisinin ustune yaz (drop-oldest)
            writeSlot = meta_.head;
            meta_.head = (meta_.head + 1) % MAX_EVENTS;
            meta_.overflowed = true;
        } else {
            writeSlot = (meta_.head + meta_.count) % MAX_EVENTS;
            meta_.count++;
        }

        const char* mode = LittleFS.exists(DATA_PATH) ? "r+" : "w+";
        File f = LittleFS.open(DATA_PATH, mode);
        if (!f) return false;
        f.seek(static_cast<uint32_t>(writeSlot) * sizeof(QueuedEvent), SeekSet);
        size_t written = f.write(reinterpret_cast<const uint8_t*>(&item), sizeof(QueuedEvent));
        f.close();

        if (written != sizeof(QueuedEvent)) return false;
        return saveMeta();
    }

    bool peekOldest(QueuedEvent& outItem) const {
        if (meta_.count == 0) return false;
        File f = LittleFS.open(DATA_PATH, "r");
        if (!f) return false;
        f.seek(static_cast<uint32_t>(meta_.head) * sizeof(QueuedEvent), SeekSet);
        size_t n = f.read(reinterpret_cast<uint8_t*>(&outItem), sizeof(QueuedEvent));
        f.close();
        return n == sizeof(QueuedEvent);
    }

    bool popOldest() {
        if (meta_.count == 0) return false;
        meta_.head = (meta_.head + 1) % MAX_EVENTS;
        meta_.count--;
        if (meta_.count == 0) {
            meta_.head = 0;
        }
        return saveMeta();
    }

    uint16_t size() const { return meta_.count; }
    bool hasOverflowed() const { return meta_.overflowed; }

private:
    QueueMeta meta_{0, 0, false};

    bool saveMeta() {
        File f = LittleFS.open(META_PATH, "w");
        if (!f) return false;
        size_t written = f.write(reinterpret_cast<const uint8_t*>(&meta_), sizeof(QueueMeta));
        f.close();
        return written == sizeof(QueueMeta);
    }
};

#endif