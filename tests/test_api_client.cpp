#include "../src/api_client.h"
#include <cassert>
#include <iostream>

int main() {
    ApiClient api;
    api.begin();

    IPAddress ip(192, 168, 1, 100);

    const char* json = "{\"delta_count\":1}";

    int code = 0;

    assert(api.connectToServer(ip, 5001, json));

    assert(!api.takeResult(code));

    AsyncClient::instance->simulateConnect();

    AsyncClient::instance->simulateResponse(
        "HTTP/1.1 201 CREATED\r\n"
    );

    api.poll();

    assert(api.takeResult(code));
    assert(code == 201);

    assert(!api.takeResult(code));

    std::cout << "HTTP 201 TEST PASSED\n";
assert(api.connectToServer(ip, 5001, json));
AsyncClient::instance->simulateConnect();

mockMillis += 2999;
api.poll();
assert(!api.takeResult(code));

mockMillis += 1;
api.poll();

assert(api.takeResult(code));
assert(code == 0);

std::cout << "TIMEOUT TEST PASSED\n";

assert(!api.ready());

mockMillis += 9999;
assert(!api.ready());

mockMillis += 1;
assert(api.ready());

std::cout << "RETRY BACKOFF TEST PASSED\n";
    return 0;
}