#include "../src/shelf_core.h"
#include <iostream>
#include <cassert>

int main() {
    SmartShelfCore core("shelf-01", "test-boot");
    StockEvent ev{};

    uint32_t time = 0;
    int eventCount = 0;

    for (int i = 0; i < 40; i++) {
        assert(!core.feedWeightSample(200.0f, time, ev));
        time += 100;
    }

    for (int i = 0; i < 40; i++) {
        if (core.feedWeightSample(150.0f, time, ev)) {
            eventCount++;

            std::cout << "Delta weight: " << ev.delta_weight_g << "\n";
            std::cout << "Delta count: " << ev.delta_count << "\n";
            std::cout << "Status: " << ev.status << "\n";

            assert(ev.delta_count == -1);
            assert(std::strcmp(ev.status, "normal") == 0);
        }
        time += 100;
    }

    assert(eventCount == 1);
SmartShelfCore gapCore("shelf-01", "gap-test");
StockEvent gapEvent{};
uint32_t t = 0;

for (int i = 0; i < 40; i++) {
    gapCore.feedWeightSample(200.0f, t, gapEvent);
    t += 100;
}

for (int i = 0; i < 40; i++) {
    if (i == 20) {
        t += 3000;
        std::cout << "3 second measurement gap\n";
    }

    if (gapCore.feedWeightSample(150.0f, t, gapEvent)) {
        std::cout << "Event time: " << t << " ms\n";
        std::cout << "Delta count: " << gapEvent.delta_count << "\n";
        std::cout << "Status: " << gapEvent.status << "\n";
    }

    t += 100;
}
    std::cout << "TEST PASSED\n";
    return 0;
}