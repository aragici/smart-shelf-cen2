#ifndef SHELF_CORE_H
#define SHELF_CORE_H

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <algorithm>

struct StockEvent {
    char device_id[24];
    char boot_id[16];
    uint32_t seq;
    char event_id[56];
    uint32_t t_ms;
    float delta_weight_g;
    int delta_count;
    char status[16]; // "normal" veya "uncertain"
};

class SmartShelfCore {
public:
    // Sistem parametreleri (10 Hz, 50 g celik civata/somun)
    static constexpr float W0 = 50.0f;
    static constexpr float W_TOL = 15.0f;
    static constexpr float INT_TOL = 12.0f;
    static constexpr float VAR_THRESH = 3.5f;
    static constexpr int HAMPEL_WIN = 7;
    static constexpr int STABLE_WIN = 12;

    // Bos raf sicaklik kaymasi (auto-zero drift) parametreleri
    static constexpr float EMPTY_BAND_G = 10.0f;     // Sifira ±10g icindeyse raf bos sayilir
    static constexpr int DRIFT_WIN_SAMPLES = 300;    // 10 Hz'de 30 sn kararli kalinca sifiri guncelle

    SmartShelfCore(const char* devId, const char* bootId) {
        std::strncpy(deviceId_, devId, sizeof(deviceId_) - 1);
        deviceId_[sizeof(deviceId_) - 1] = '\0';
        std::strncpy(bootId_, bootId, sizeof(bootId_) - 1);
        bootId_[sizeof(bootId_) - 1] = '\0';
        reset();
    }

    void reset() {
        hCount_ = 0;
        vCount_ = 0;
        vIdx_ = 0;
        initialized_ = false;
        inMotion_ = false;
        stableCount_ = 0;
        emptyStableCount_ = 0;
        lastStable_ = 0.0f;
        zeroOffset_ = 0.0f;
        seq_ = 0;
    }

    float getZeroOffset() const { return zeroOffset_; }

    // Cem'in 10 Hz moving-average ciktisini (W_net) buraya paslayacagiz.
    // Gercek bir stok olayi olusursa true doner ve outEvent'i doldurur.
    bool feedWeightSample(float w_net_g, uint32_t t_ms, StockEvent& outEvent) {
        // 1) 7 orneklik Hampel/MAD kayan penceresi
        if (hCount_ < HAMPEL_WIN) {
            hBuf_[hCount_++] = w_net_g;
            if (hCount_ < HAMPEL_WIN) return false;
        } else {
            for (int i = 0; i < HAMPEL_WIN - 1; ++i) hBuf_[i] = hBuf_[i + 1];
            hBuf_[HAMPEL_WIN - 1] = w_net_g;
        }

        float filtered = applyHampelCenter();

        // 2) 1.2 sn (12 ornek) varyans penceresi
        vBuf_[vIdx_] = filtered;
        vIdx_ = (vIdx_ + 1) % STABLE_WIN;
        if (vCount_ < STABLE_WIN) {
            vCount_++;
            if (vCount_ == STABLE_WIN) {
                lastStable_ = computeMean();
                initialized_ = true;
            }
            return false;
        }

        float mean = computeMean();
        float var = computeVariance(mean);

        if (var > VAR_THRESH) {
            inMotion_ = true;
            stableCount_ = 0;
            emptyStableCount_ = 0;
            return false;
        }

        // 3) Hareket sonrasi yeni kararli durum ve olay tespiti
        if (inMotion_) {
            stableCount_++;
            if (stableCount_ >= STABLE_WIN) {
                float dw = mean - lastStable_;
                lastStable_ = mean;
                inMotion_ = false;
                stableCount_ = 0;
                emptyStableCount_ = 0;

                if (std::fabs(dw) > W_TOL) {
                    int n = static_cast<int>(std::lround(dw / W0));
                    bool isNormal = (n != 0) && (std::fabs(dw - n * W0) <= INT_TOL);

                    seq_++;
                    std::strncpy(outEvent.device_id, deviceId_, sizeof(outEvent.device_id) - 1);
                    outEvent.device_id[sizeof(outEvent.device_id) - 1] = '\0';
                    std::strncpy(outEvent.boot_id, bootId_, sizeof(outEvent.boot_id) - 1);
                    outEvent.boot_id[sizeof(outEvent.boot_id) - 1] = '\0';
                    outEvent.seq = seq_;
                    std::snprintf(outEvent.event_id, sizeof(outEvent.event_id),
                                  "%s-%s-%04lu", deviceId_, bootId_, (unsigned long)seq_);
                    outEvent.t_ms = t_ms;
                    outEvent.delta_weight_g = dw;
                    outEvent.delta_count = n;
                    std::strncpy(outEvent.status, isNormal ? "normal" : "uncertain",
                                 sizeof(outEvent.status) - 1);
                    outEvent.status[sizeof(outEvent.status) - 1] = '\0';
                    return true;
                }
            }
            return false;
        }

        // 4) Auto-zero drift: raf uzun sure bos ve kararliysa sifir tabanini guncelle
        if (std::fabs(mean - zeroOffset_) <= EMPTY_BAND_G) {
            emptyStableCount_++;
            if (emptyStableCount_ >= DRIFT_WIN_SAMPLES) {
                zeroOffset_ = mean;
                lastStable_ = mean;
                emptyStableCount_ = 0;
            }
        } else {
            emptyStableCount_ = 0;
        }

        return false;
    }

    // Aleyna ile kesinlesen JSON formatini uretir (device_ts null veya UTC ISO-8601)
    static void toJson(const StockEvent& ev, const char* deviceTsIsoOrNull, char* outBuf, size_t bufSize) {
        if (deviceTsIsoOrNull && deviceTsIsoOrNull[0] != '\0') {
            std::snprintf(
                outBuf, bufSize,
                "{\"device_id\":\"%s\",\"event_id\":\"%s\",\"boot_id\":\"%s\","
                "\"seq\":%lu,\"device_ts\":\"%s\",\"t_ms\":%lu,"
                "\"delta_weight_g\":%.2f,\"delta_count\":%d,\"status\":\"%s\"}",
                ev.device_id, ev.event_id, ev.boot_id,
                (unsigned long)ev.seq, deviceTsIsoOrNull, (unsigned long)ev.t_ms,
                ev.delta_weight_g, ev.delta_count, ev.status
            );
        } else {
            std::snprintf(
                outBuf, bufSize,
                "{\"device_id\":\"%s\",\"event_id\":\"%s\",\"boot_id\":\"%s\","
                "\"seq\":%lu,\"device_ts\":null,\"t_ms\":%lu,"
                "\"delta_weight_g\":%.2f,\"delta_count\":%d,\"status\":\"%s\"}",
                ev.device_id, ev.event_id, ev.boot_id,
                (unsigned long)ev.seq, (unsigned long)ev.t_ms,
                ev.delta_weight_g, ev.delta_count, ev.status
            );
        }
    }

private:
    char deviceId_[24];
    char bootId_[16];
    float hBuf_[HAMPEL_WIN];
    int hCount_;
    float vBuf_[STABLE_WIN];
    int vCount_;
    int vIdx_;
    bool initialized_;
    bool inMotion_;
    int stableCount_;
    int emptyStableCount_;
    float lastStable_;
    float zeroOffset_;
    uint32_t seq_;

    float applyHampelCenter() const {
        float tmp[HAMPEL_WIN];
        for (int i = 0; i < HAMPEL_WIN; ++i) tmp[i] = hBuf_[i];
        std::sort(tmp, tmp + HAMPEL_WIN);
        float med = tmp[HAMPEL_WIN / 2];

        float dev[HAMPEL_WIN];
        for (int i = 0; i < HAMPEL_WIN; ++i) dev[i] = std::fabs(hBuf_[i] - med);
        std::sort(dev, dev + HAMPEL_WIN);
        float mad = dev[HAMPEL_WIN / 2];

        float sigma = 1.4826f * (mad > 0.25f ? mad : 0.25f);
        float center = hBuf_[HAMPEL_WIN / 2];
        return (std::fabs(center - med) > 3.0f * sigma) ? med : center;
    }

    float computeMean() const {
        float sum = 0.0f;
        for (int i = 0; i < STABLE_WIN; ++i) sum += vBuf_[i];
        return sum / STABLE_WIN;
    }

    float computeVariance(float mean) const {
        float sumSq = 0.0f;
        for (int i = 0; i < STABLE_WIN; ++i) {
            float d = vBuf_[i] - mean;
            sumSq += d * d;
        }
        return sumSq / STABLE_WIN;
    }
};

#endif