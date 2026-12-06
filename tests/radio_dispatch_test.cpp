#include <Arduino.h>
#include <cassert>
#include <cstdio>
#include <esp_system.h>
#include <esp_timer.h>
#include <deque>
#include <vector>
#include "wblp.h"
#include "wblp_hardware.h"
#include "link_board.h"
#include "link_build.h"
#include "wifi_scan.h"
#include "ble_scan.h"
#include "network_station.h"
#include "network_diagnostics.h"
#include "mdns_discovery.h"

void setup();
void loop();
EspStub ESP;

namespace {
std::deque<uint8_t> rx;
std::vector<uint8_t> tx;
uint32_t now;
bool ledOn, diagnosticGet, diagnosticPreview;
constexpr int64_t bootOffsetUs = 5000000000000;
uint32_t sentBytes, readBytes;
uint16_t seq;
bool wifi, ble, network, failWifiStop;
uint8_t diagnostic, discovery, service, gatt;
unsigned gattStarts, readStarts;
uint8_t gattRead;

void command(uint8_t kind, const uint8_t* payload = nullptr, uint16_t length = 0) {
    uint8_t wire[WBLP_WIRE];
    const size_t size = wblp_encode(wire, kind, ++seq, payload, length);
    rx.insert(rx.end(), wire, wire + size);
    tx.clear();
    loop();
}

WblpFrame expect(uint8_t kind, uint8_t first, uint16_t size) {
    static WblpDecoder decoder{};
    decoder = {};
    WblpFrame response{};
    unsigned seen = 0;
    for(auto byte : tx) seen += wblp_feed(&decoder, byte, &response);
    assert(seen == 1 && response.sequence == seq && response.type == kind && response.size == size);
    if(size) assert(response.payload[0] == first);
    return response;
}

void corruptPing() {
    uint8_t wire[WBLP_WIRE];
    const size_t length = wblp_encode(wire, WBLP_PING, ++seq, nullptr, 0);
    wire[6] ^= 0x10; // Change one byte in the otherwise valid sequence field.
    rx.insert(rx.end(), wire, wire + length);
    tx.clear();
    loop();
    assert(tx.empty());
}
}

uint32_t millis() { return now; }
void neopixelWrite(uint8_t pin, uint8_t red, uint8_t green, uint8_t blue) {
    assert(pin == LinkRgbLed && red == 0 && green == 0 && (blue == 0 || blue == 12));
    ledOn = blue != 0;
}
int64_t esp_timer_get_time() { return bootOffsetUs + int64_t(now) * 1000; }
esp_reset_reason_t esp_reset_reason() { return ESP_RST_BROWNOUT; }
void delay(unsigned duration) { now += duration; }
int HardwareSerial::available() { return !rx.empty(); }
int HardwareSerial::read() {
    const int byte = rx.front();
    rx.pop_front();
    ++readBytes;
    return byte;
}
size_t HardwareSerial::write(const uint8_t* data, size_t size) {
    tx.insert(tx.end(), data, data + size);
    sentBytes += size;
    return size;
}

namespace wifi_scan {
void start() { assert(!ble && !network); wifi = true; }
void stop() { if(!failWifiStop) wifi = false; }
void update() {}
bool inactive() { return !wifi; }
uint8_t state() { return wifi ? WBLP_WIFI_RUNNING : WBLP_WIFI_IDLE; }
uint8_t count() { return 0; }
uint16_t retained() { return 0; }
uint16_t detected() { return 0; }
bool record(uint8_t, uint8_t (&)[WBLP_WIFI_RECORD_SIZE]) { return false; }
bool full_record(uint16_t index, uint8_t (&out)[WBLP_WIFI_FULL_RECORD_SIZE]) {
    if(!wifi || index != 258) return false;
    out[WBLP_WIFI_INDEX] = static_cast<uint8_t>(index);
    out[WBLP_WIFI_FULL_INDEX_HIGH] = static_cast<uint8_t>(index >> 8);
    return true;
}
}

namespace ble_scan {
void start() { assert(!wifi && !network); ble = true; }
void stop() { ble = false; gatt = gattRead = WBLP_WIFI_IDLE; }
void update() {}
bool inactive() { return !ble; }
uint8_t state() { return ble ? WBLP_WIFI_RUNNING : WBLP_WIFI_IDLE; }
uint8_t count() { return 0; }
bool record(uint8_t, uint8_t (&)[WBLP_BLE_RECORD_SIZE]) { return false; }
}

namespace ble_gatt {
void start(uint8_t index) {
    ++gattStarts;
    assert(!wifi && !network);
    gatt = index == 0 ? WBLP_WIFI_RUNNING : WBLP_WIFI_FAILED;
    if(gatt == WBLP_WIFI_RUNNING) ble = true;
}
void stop() { ble_scan::stop(); }
void update() {}
void snapshot(uint8_t (&out)[WBLP_BLE_GATT_STATE_SIZE]) {
    out[0] = gatt;
    out[1] = gatt == WBLP_WIFI_READY;
    out[2] = 0;
}
bool record(uint8_t index, uint8_t (&out)[WBLP_BLE_GATT_RECORD_SIZE]) {
    if(gatt != WBLP_WIFI_READY || index) return false;
    memset(out, 0, sizeof(out));
    out[1] = 2;
    out[WBLP_BLE_GATT_UUID + 1] = 0x18;
    out[WBLP_BLE_GATT_PRIMARY] = 1;
    return true;
}
void characteristic_state(uint8_t service, uint8_t (&out)[WBLP_BLE_CHAR_STATE_SIZE]) {
    out[0] = service;
    out[1] = service == 0 ? gatt : WBLP_WIFI_FAILED;
    out[2] = out[1] == WBLP_WIFI_READY;
    out[3] = 0;
}
bool characteristic_record(
    uint8_t service, uint8_t index, uint8_t (&out)[WBLP_BLE_CHAR_RECORD_SIZE]) {
    if(gatt != WBLP_WIFI_READY || service || index) return false;
    memset(out, 0, sizeof(out));
    out[2] = 2;
    out[WBLP_BLE_CHAR_PROPERTIES] = WBLP_BLE_CHAR_READ | WBLP_BLE_CHAR_NOTIFY;
    out[WBLP_BLE_CHAR_UUID + 1] = 0x2a;
    return true;
}

void read_start(uint8_t service, uint8_t index) {
    ++readStarts;
    assert(!wifi && !network);
    gattRead = gatt == WBLP_WIFI_READY && !service && !index ? WBLP_WIFI_RUNNING : WBLP_WIFI_FAILED;
    if(gattRead == WBLP_WIFI_RUNNING) ble = true;
}
void read_stop() {
    if(gattRead == WBLP_WIFI_RUNNING) ble = false;
    gattRead = WBLP_WIFI_IDLE;
}
uint8_t read_snapshot(uint8_t (&out)[WBLP_BLE_READ_RESULT_MAX]) {
    out[0] = gattRead;
    out[1] = gattRead == WBLP_WIFI_READY ? 2 : 0;
    if(out[1]) {
        out[2] = 0xde;
        out[3] = 0xad;
    }
    return WBLP_BLE_READ_HEADER + out[1];
}

}

namespace network_station {
uint8_t connect(const uint8_t*) {
    assert(!wifi && !ble);
    network = true;
    return WBLP_NET_CONNECTING;
}
void stop() { network = false; }
bool inactive() { return !network; }
bool connected() { return network; }
bool gateway_target(uint8_t* out) {
    if(!network) return false;
    out[0] = 192;
    return true;
}
void update() {}
void snapshot(uint8_t (&out)[WBLP_NET_STATE_LEN]) {
    memset(out, 0, sizeof(out));
    out[0] = network ? WBLP_NET_CONNECTING : WBLP_NET_IDLE;
}
}

namespace network_diagnostics {
static bool range_active;
void range_start(uint8_t block) { range_active = network && block < WBLP_RANGE_BLOCKS; }
void range_stop() { range_active = false; }
void range_snapshot(uint8_t (&out)[WBLP_RANGE_SIZE]) {
    memset(out, 0, sizeof(out));
    out[0] = range_active ? WBLP_RANGE_RUNNING : WBLP_RANGE_IDLE;
}
void gateway(const uint8_t* address) { if(address[0]) diagnostic = WBLP_DIAG_PING; }
void lookup(const uint8_t*, const uint8_t* name, size_t size) {
    if(network && wblp_diag_valid_name(name, size)) diagnostic = WBLP_DIAG_DNS;
}
void tcp(const uint8_t* p, size_t size) {
    if(network && wblp_diag_valid_endpoint(p, size)) diagnostic = WBLP_DIAG_TCP;
}
void head(const uint8_t* p, size_t size, bool tls, bool get, bool preview, bool) {
    diagnosticGet = get;
    diagnosticPreview = preview;
    if(network && size >= WBLP_DIAG_ENDPOINT_LEN &&
       wblp_diag_valid_endpoint(p, WBLP_DIAG_ENDPOINT_LEN)) diagnostic = tls ? WBLP_DIAG_HTTPS : WBLP_DIAG_HTTP;
}
void cancel() { diagnostic = 0; }
void update() {}
size_t take_preview(uint8_t*) { return 0; }
bool content_length(uint32_t& length) {
    if(diagnostic != WBLP_DIAG_HTTP && diagnostic != WBLP_DIAG_HTTPS) return false;
    length = 123456789;
    return true;
}
size_t snapshot(uint8_t (&out)[WBLP_DIAG_HTTP_RESULT_LEN]) {
    memset(out, 0, sizeof(out));
    out[0] = diagnostic;
    if(diagnostic) out[1] = WBLP_DIAG_RUNNING;
    return diagnostic == WBLP_DIAG_HTTP || diagnostic == WBLP_DIAG_HTTPS ? WBLP_DIAG_HTTP_RESULT_LEN : WBLP_DIAG_RESULT_LEN;
}
}

namespace mdns_discovery {
void start(uint8_t type) {
    service = type;
    discovery = network ? WBLP_WIFI_RUNNING : WBLP_WIFI_FAILED;
}
void stop() { discovery = WBLP_WIFI_IDLE; }
void update() {}
void snapshot(uint8_t (&out)[3]) { out[0] = discovery; out[1] = service; out[2] = 0; }
bool record(uint8_t, uint8_t (&)[WBLP_MDNS_RECORD_SIZE]) { return false; }
}

int main() {
    setup();
    command(WBLP_BLE_START);
    assert(!ble && tx.empty());
    command(WBLP_HW_STATUS);
    assert(tx.empty());
    command(WBLP_HELLO);
    expect(WBLP_HELLO_ACK, 0, 0);
    command(WBLP_GET_CAPS);
    expect(WBLP_CAPS, WBLP_CAP_WIFI | WBLP_CAP_BLE | WBLP_CAP_WIFI_FULL | WBLP_CAP_NETWORK | WBLP_CAP_DIAGNOSTICS | WBLP_CAP_TCP | WBLP_CAP_HTTP | WBLP_CAP_HTTPS, 1);
    command(WBLP_GET_EXTRA_CAPS);
    expect(WBLP_EXTRA_CAPS, WBLP_EXTRA_MDNS | WBLP_EXTRA_HARDWARE | WBLP_EXTRA_LED | WBLP_EXTRA_HTTP_GET | WBLP_EXTRA_BLE_GATT | WBLP_EXTRA_BLE_CHAR | WBLP_EXTRA_HTTP_PATH | WBLP_EXTRA_BLE_READ, 1);
    corruptPing();
    const uint32_t priorTx = sentBytes;
    command(WBLP_HW_STATUS);
    auto status = expect(WBLP_HW_STATUS_RESULT, uint8_t(esp_timer_get_time() / 1000000), WBLP_HW_STATUS_LEN);
    assert(wblp_u32(status.payload + WBLP_HW_UPTIME) == bootOffsetUs / 1000000);
    assert(status.payload[WBLP_HW_RESET] == WBLP_HW_RESET_BROWNOUT);
    unsigned major, minor, patch;
    assert(std::sscanf(LINK_BUILD_VERSION, "%u.%u.%u", &major, &minor, &patch) == 3);
    assert(status.payload[WBLP_HW_VERSION] == major);
    assert(status.payload[WBLP_HW_VERSION + 1] == minor);
    assert(status.payload[WBLP_HW_VERSION + 2] == patch);
    assert(status.payload[WBLP_HW_ACTIVE] == 0);
    assert(wblp_u32(status.payload + WBLP_HW_FREE_HEAP) == ESP.getFreeHeap());
    assert(wblp_u32(status.payload + WBLP_HW_MIN_HEAP) == ESP.getMinFreeHeap());
    assert(wblp_u32(status.payload + WBLP_HW_FREE_PSRAM) == ESP.getFreePsram());
    assert(wblp_u32(status.payload + WBLP_HW_RX_BYTES) == readBytes);
    assert(wblp_u32(status.payload + WBLP_HW_TX_BYTES) == priorTx);
    assert(wblp_u32(status.payload + WBLP_HW_RX_FRAMES) == 6);
    assert(wblp_u32(status.payload + WBLP_HW_CRC_ERRORS) == 1);
    assert(wblp_u32(status.payload + WBLP_HW_HELLO_COUNT) == 1);
    assert(wblp_u32(status.payload + WBLP_HW_EXPIRED_SESSIONS) == 0);
    constexpr uint8_t tests = WBLP_HW_TEST_CRC | WBLP_HW_TEST_CODEC | WBLP_HW_TEST_RAM;
    command(WBLP_HW_IDENTIFY);
    expect(WBLP_HW_IDENTIFY_ACK, 0, 0);
    assert(ledOn);
    now += 2000;
    loop();
    assert(!ledOn);
    command(WBLP_HW_IDENTIFY);
    assert(ledOn);
    command(WBLP_SHUTDOWN);
    expect(WBLP_BYE, 0, 0);
    assert(!ledOn);
    command(WBLP_HELLO);
    expect(WBLP_HELLO_ACK, 0, 0);
    command(WBLP_HW_TEST);
    const auto test = expect(WBLP_HW_TEST_RESULT, tests, WBLP_HW_TEST_LEN);
    assert(test.payload[1] == tests);
    command(WBLP_WIFI_START);
    expect(WBLP_WIFI_STATE, WBLP_WIFI_RUNNING, 2);
    command(WBLP_HW_STATUS);
    status = expect(WBLP_HW_STATUS_RESULT, uint8_t(esp_timer_get_time() / 1000000), WBLP_HW_STATUS_LEN);
    assert(status.payload[WBLP_HW_ACTIVE] == WBLP_HW_WIFI_ACTIVE);
    assert(wifi);
    command(WBLP_WIFI_FULL_STATUS);
    expect(WBLP_WIFI_FULL_STATE, WBLP_WIFI_RUNNING, WBLP_WIFI_FULL_STATE_SIZE);
    const uint8_t index[] = {2, 1};
    command(WBLP_WIFI_FULL_ITEM, index, 1);
    assert(tx.empty());
    command(WBLP_WIFI_FULL_ITEM, index, sizeof(index));
    expect(WBLP_WIFI_FULL_RECORD, 2, WBLP_WIFI_FULL_RECORD_SIZE);

    const uint8_t gattIndex = 0;
    command(WBLP_BLE_GATT_START);
    assert(tx.empty() && gattStarts == 0);
    command(WBLP_BLE_GATT_START, &gattIndex, 1);
    expect(WBLP_BLE_GATT_STATE, WBLP_WIFI_FAILED, WBLP_BLE_GATT_STATE_SIZE);
    assert(gattStarts == 0 && wifi && !ble);
    const uint8_t readIndices[] = {0, 0};
    command(WBLP_BLE_READ_START, readIndices, sizeof(readIndices));
    expect(WBLP_BLE_READ_RESULT, WBLP_WIFI_FAILED, WBLP_BLE_READ_HEADER);
    assert(readStarts == 0 && wifi && !ble);

    failWifiStop = true;
    command(WBLP_BLE_START);
    expect(WBLP_BLE_STATE, WBLP_WIFI_FAILED, 2);
    assert(wifi && !ble);
    failWifiStop = false;
    command(WBLP_BLE_START);
    expect(WBLP_BLE_STATE, WBLP_WIFI_RUNNING, 2);
    assert(!wifi && ble);

    command(WBLP_WIFI_START);
    assert(wifi && !ble);
    command(WBLP_BLE_START);
    assert(!wifi && ble);
    command(WBLP_BLE_STOP);
    expect(WBLP_BLE_STATE, WBLP_WIFI_IDLE, 2);
    assert(!wifi && !ble);
    command(WBLP_BLE_GATT_START, &gattIndex, 1);
    expect(WBLP_BLE_GATT_STATE, WBLP_WIFI_RUNNING, WBLP_BLE_GATT_STATE_SIZE);
    assert(gattStarts == 1 && ble);
    gatt = WBLP_WIFI_READY;
    ble = false;
    command(WBLP_BLE_GATT_STATUS);
    assert(expect(WBLP_BLE_GATT_STATE, WBLP_WIFI_READY, WBLP_BLE_GATT_STATE_SIZE).payload[1] == 1);
    command(WBLP_BLE_GATT_ITEM, &gattIndex, 1);
    assert(expect(WBLP_BLE_GATT_RECORD, 0, WBLP_BLE_GATT_RECORD_SIZE).payload[WBLP_BLE_GATT_PRIMARY] == 1);
    const uint8_t charIndices[] = {0, 0};
    command(WBLP_BLE_CHAR_ITEM, charIndices, 1);
    assert(tx.empty());
    command(WBLP_BLE_CHAR_STATUS, charIndices, 1);
    auto charState = expect(WBLP_BLE_CHAR_STATE, 0, WBLP_BLE_CHAR_STATE_SIZE);
    assert(charState.payload[1] == WBLP_WIFI_READY && charState.payload[2] == 1);
    command(WBLP_BLE_CHAR_ITEM, charIndices, sizeof(charIndices));
    auto characteristic = expect(WBLP_BLE_CHAR_RECORD, 0, WBLP_BLE_CHAR_RECORD_SIZE);
    assert(characteristic.payload[2] == 2);
    assert(characteristic.payload[WBLP_BLE_CHAR_PROPERTIES] == (WBLP_BLE_CHAR_READ | WBLP_BLE_CHAR_NOTIFY));
    const uint8_t invalidService[] = {WBLP_BLE_GATT_MAX};
    command(WBLP_BLE_CHAR_STATUS, invalidService, sizeof(invalidService));
    assert(expect(WBLP_BLE_CHAR_STATE, WBLP_BLE_GATT_MAX, WBLP_BLE_CHAR_STATE_SIZE).payload[1] == WBLP_WIFI_FAILED);
    command(WBLP_BLE_READ_START, charIndices, 1);
    assert(tx.empty() && readStarts == 0);
    command(WBLP_BLE_READ_START, charIndices, sizeof(charIndices));
    expect(WBLP_BLE_READ_RESULT, WBLP_WIFI_RUNNING, WBLP_BLE_READ_HEADER);
    assert(ble && readStarts == 1);
    gattRead = WBLP_WIFI_READY;
    ble = false;
    command(WBLP_BLE_READ_STATUS);
    const auto value = expect(WBLP_BLE_READ_RESULT, WBLP_WIFI_READY, WBLP_BLE_READ_HEADER + 2);
    assert(value.payload[1] == 2 && value.payload[2] == 0xde && value.payload[3] == 0xad);
    command(WBLP_BLE_READ_STOP);
    expect(WBLP_BLE_READ_RESULT, WBLP_WIFI_IDLE, WBLP_BLE_READ_HEADER);
    command(WBLP_BLE_READ_START, charIndices, sizeof(charIndices));
    assert(ble && readStarts == 2);
    command(WBLP_BLE_READ_STOP);
    expect(WBLP_BLE_READ_RESULT, WBLP_WIFI_IDLE, WBLP_BLE_READ_HEADER);
    assert(!ble);
    command(WBLP_BLE_GATT_STOP);
    expect(WBLP_BLE_GATT_STATE, WBLP_WIFI_IDLE, WBLP_BLE_GATT_STATE_SIZE);
    command(WBLP_BLE_START);
    now += 4000;
    loop();
    assert(!wifi && !ble);
    command(WBLP_BLE_START);
    assert(tx.empty() && !ble);

    const uint8_t open[] = {0x12, 2, 3, 4, 5, 6, WBLP_WIFI_AUTH_OPEN, 1, 0, 'A'};
    command(WBLP_HELLO);
    command(WBLP_HW_STATUS);
    status = expect(WBLP_HW_STATUS_RESULT, uint8_t(esp_timer_get_time() / 1000000), WBLP_HW_STATUS_LEN);
    assert(wblp_u32(status.payload + WBLP_HW_EXPIRED_SESSIONS) == 1);
    assert(wblp_u32(status.payload + WBLP_HW_HELLO_COUNT) == 3);
    command(WBLP_WIFI_START);
    command(WBLP_NET_CONNECT, open, sizeof(open) - 1);
    expect(WBLP_NET_STATE, WBLP_NET_BAD_REQUEST, WBLP_NET_STATE_LEN);
    assert(wifi && !network);
    command(WBLP_NET_CONNECT, open, sizeof(open));
    expect(WBLP_NET_STATE, WBLP_NET_CONNECTING, WBLP_NET_STATE_LEN);
    assert(network && !wifi);
    const uint8_t block = 0;
    command(WBLP_RANGE_START, &block, 1);
    expect(WBLP_RANGE_RESULT, WBLP_RANGE_RUNNING, WBLP_RANGE_SIZE);
    command(WBLP_RANGE_STATUS);
    expect(WBLP_RANGE_RESULT, WBLP_RANGE_RUNNING, WBLP_RANGE_SIZE);
    command(WBLP_RANGE_STOP);
    expect(WBLP_RANGE_RESULT, WBLP_RANGE_IDLE, WBLP_RANGE_SIZE);
    command(WBLP_NET_PING_GATEWAY);
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_PING, WBLP_DIAG_RESULT_LEN);
    command(WBLP_NET_DIAG_CANCEL);
    expect(WBLP_NET_DIAG_RESULT, 0, WBLP_DIAG_RESULT_LEN);
    const uint8_t name[] = "example.test";
    command(WBLP_NET_DNS_LOOKUP, name, sizeof(name) - 1);
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_DNS, WBLP_DIAG_RESULT_LEN);
    command(WBLP_NET_DIAG_CANCEL);
    const uint8_t endpoint[] = {192, 168, 0, 1, 80, 0};
    command(WBLP_NET_TCP_CHECK, endpoint, sizeof(endpoint));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_TCP, WBLP_DIAG_RESULT_LEN);
    command(WBLP_NET_DIAG_CANCEL);
    command(WBLP_NET_HTTP_HEAD, endpoint, sizeof(endpoint));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_HTTP, WBLP_DIAG_HTTP_RESULT_LEN);
    command(WBLP_NET_DIAG_CANCEL);
    command(WBLP_NET_HTTPS_HEAD, endpoint, sizeof(endpoint));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_HTTPS, WBLP_DIAG_HTTP_RESULT_LEN);
    assert(!diagnosticGet);
    command(WBLP_NET_HTTP_GET, endpoint, sizeof(endpoint));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_HTTP, WBLP_DIAG_HTTP_RESULT_LEN);
    assert(diagnosticGet);
    command(WBLP_NET_HTTPS_GET, endpoint, sizeof(endpoint));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_HTTPS, WBLP_DIAG_HTTP_RESULT_LEN);
    assert(diagnosticGet);
    command(WBLP_NET_HTTP_LENGTH);
    auto length = expect(WBLP_NET_HTTP_LENGTH_RESULT, 1, WBLP_HTTP_LENGTH_RESULT_LEN);
    assert(wblp_u32(length.payload + 1) == 123456789);
    command(WBLP_NET_DIAG_CANCEL);
    command(WBLP_NET_HTTP_LENGTH);
    length = expect(WBLP_NET_HTTP_LENGTH_RESULT, 0, WBLP_HTTP_LENGTH_RESULT_LEN);
    assert(wblp_u32(length.payload + 1) == 0);
    const uint8_t preview[] = {0, 192, 168, 0, 1, 80, 0};
    command(WBLP_NET_HTTP_PREVIEW_START, preview, sizeof(preview));
    expect(WBLP_NET_DIAG_RESULT, WBLP_DIAG_HTTP, WBLP_DIAG_HTTP_RESULT_LEN);
    assert(diagnosticGet && diagnosticPreview);
    command(WBLP_NET_HTTP_PREVIEW);
    expect(WBLP_NET_HTTP_PREVIEW, 0, 0);
    const uint8_t type = 2;
    command(WBLP_MDNS_START, &type, 1);
    expect(WBLP_MDNS_STATE, WBLP_WIFI_RUNNING, 3);
    assert(!diagnostic && service == type);
    command(WBLP_MDNS_STOP);
    expect(WBLP_MDNS_STATE, WBLP_WIFI_IDLE, 3);
    command(WBLP_MDNS_START, &type, 1);
    command(WBLP_BLE_START);
    expect(WBLP_BLE_STATE, WBLP_WIFI_FAILED, 2);
    assert(network && !ble);
    command(WBLP_NET_DISCONNECT);
    expect(WBLP_NET_STATE, WBLP_NET_IDLE, WBLP_NET_STATE_LEN);
    assert(!network && !diagnostic && discovery == WBLP_WIFI_IDLE);
    command(WBLP_NET_CONNECT, open, sizeof(open));
    now += 4000;
    loop();
    assert(!network);
}
