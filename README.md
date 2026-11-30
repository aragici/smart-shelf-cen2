# Smart Shelf — CEN-2 Firmware (ESP8266 / NodeMCU)

Embedded signal filtering, stock event detection, offline LittleFS buffering, and HTTP event transmission module for the Smart Shelf Inventory Tracking project.

## Features
- **Outlier Rejection:** 7-sample Hampel (MAD) filter on 10 Hz pre-filtered weight input (`W_net`).
- **Event Detection:** 1.2 s (12-sample) sliding-window variance check (`VAR_THRESH = 3.5 g²`).
- **Count & Status Labeling:** Single-SKU baseline (`w0 = 50 g`, `W_TOL = 15 g`, `INT_TOL = ±12 g`), outputs `"normal"` or `"uncertain"`.
- **Auto-Zero Drift:** Updates zero baseline when the shelf remains empty (±10 g) and stable for 30 s.
- **Offline FIFO Buffer:** 500-event LittleFS circular queue (`drop-oldest` on overflow) with FIFO replay; removes oldest record on HTTP `2xx`.

## Project Structure
- `src/shelf_core.h` — Hardware-independent C++ filtering, drift, event detection, and JSON serializer.
- `src/event_queue.h` — LittleFS 500-event persistent FIFO circular buffer.
- `src/main.cpp` — NodeMCU (ESP8266) loop, NTP sync, Wi-Fi/HTTP `POST` client, and sensor integration hook.
- `platformio.ini` — PlatformIO config (`nodemcuv2`, Arduino framework, LittleFS).

## Integration Points

### Hardware Layer (Cem — EEN)
Replace the temporary mock inside `readNetWeightGrams()` in `src/main.cpp` with the calibrated 3-sample moving-average HX711 net weight output (in grams).

### Backend API (Aleyna — CEN-1)
Set `WIFI_SSID`, `WIFI_PASS`, and `API_URL` in `src/main.cpp`. Finalized events are sent via `POST /api/v1/events`:

```json
{
  "device_id": "shelf-01",
  "event_id": "shelf-01-b1a2c3-0001",
  "boot_id": "b1a2c3",
  "seq": 1,
  "device_ts": "2026-11-30T11:00:00Z",
  "t_ms": 14250,
  "delta_weight_g": -50.00,
  "delta_count": -1,
  "status": "normal"
}