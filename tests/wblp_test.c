#include "wblp_range.h"
#include <assert.h>
#include "wblp.h"
#include "wblp_wifi.h"
#include "wblp_ble.h"
#include "wblp_network.h"

static unsigned feed(WblpDecoder* decoder, const uint8_t* bytes, size_t size, WblpFrame* frame) {
    unsigned frames = 0;
    for(size_t i = 0; i < size; ++i) frames += wblp_feed(decoder, bytes[i], frame);
    return frames;
}

static void test_wifi_payloads(void) {
    const uint8_t too_many[] = {WBLP_WIFI_READY, WBLP_WIFI_MAX + 1};
    const uint8_t stale_count[] = {WBLP_WIFI_RUNNING, 1};
    const uint8_t ready[] = {WBLP_WIFI_READY, WBLP_WIFI_MAX};
    assert(!wblp_wifi_valid_state(too_many, sizeof(too_many)));
    assert(!wblp_wifi_valid_state(stale_count, sizeof(stale_count)));
    assert(wblp_wifi_valid_state(ready, sizeof(ready)));

    uint8_t record[WBLP_WIFI_RECORD_SIZE] = {0};
    record[WBLP_WIFI_CHANNEL] = 11;
    assert(wblp_wifi_valid_record(record, sizeof(record)));
    assert(!wblp_wifi_valid_record(record, sizeof(record) - 1));
    record[WBLP_WIFI_SSID_LENGTH] = WBLP_WIFI_SSID_MAX + 1;
    assert(!wblp_wifi_valid_record(record, sizeof(record)));
    record[WBLP_WIFI_SSID_LENGTH] = WBLP_WIFI_SSID_MAX;
    record[WBLP_WIFI_INDEX] = WBLP_WIFI_MAX;
    assert(!wblp_wifi_valid_record(record, sizeof(record)));
    assert(strcmp(wblp_wifi_security(WBLP_WIFI_AUTH_OPEN), "Open (no encryption)") == 0);
    assert(strcmp(wblp_wifi_security(WBLP_WIFI_AUTH_WEP), "WEP (legacy)") == 0);
    assert(strcmp(wblp_wifi_security(WBLP_WIFI_AUTH_WPA3), "WPA3 Personal") == 0);
    assert(strcmp(wblp_wifi_security(254), "Unknown security") == 0);
    uint8_t full[WBLP_WIFI_FULL_RECORD_SIZE] = {0};
    full[WBLP_WIFI_CHANNEL] = 11;
    full[WBLP_WIFI_INDEX] = 2;
    full[WBLP_WIFI_FULL_INDEX_HIGH] = 1;
    assert(wblp_wifi_valid_full_record(full, sizeof(full)));
    assert(wblp_wifi_full_index(full) == 258);
    const uint8_t partial[] = {WBLP_WIFI_READY, 44, 1, 0, 2};
    const uint8_t invalid[] = {WBLP_WIFI_READY, 0, 2, 1, 0};
    const uint8_t running[] = {WBLP_WIFI_RUNNING, 0, 0, 0, 0};
    assert(wblp_wifi_valid_full_state(partial, sizeof(partial)));
    assert(wblp_wifi_valid_full_state(running, sizeof(running)));
    assert(!wblp_wifi_valid_full_state(invalid, sizeof(invalid)));
}

static void test_ble_advertising(void) {
    const uint8_t bytes[] = {2, 1, 6, 2, 8, 'x', 3, 9, 'O', 'K',
                             3, 0xff, 0x4c, 0, 3, 3, 0x0d, 0x18, 7, 9, 'X'};
    WblpBleAdvertising adv = wblp_ble_parse(bytes, sizeof(bytes));
    assert(adv.name_length == 2 && memcmp(adv.name, "OK", 2) == 0);
    assert(adv.flags_present && adv.flags == 6);
    assert(adv.company_present && adv.company == 0x004c);
    assert(adv.service_bytes == 2 && adv.service[0] == 0x0d);
    adv = wblp_ble_parse(bytes, 2);
    assert(!adv.flags_present && !adv.name && !adv.service);
    const uint8_t malformed_uuid[] = {4, 3, 1, 2, 3};
    assert(!wblp_ble_parse(malformed_uuid, sizeof(malformed_uuid)).service);
    const uint8_t long_uuid[] = {17, 7, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    adv = wblp_ble_parse(long_uuid, sizeof(long_uuid));
    assert(adv.service_bytes == 16 && adv.service[15] == 15);
    uint8_t record[WBLP_BLE_RECORD_SIZE] = {0};
    assert(wblp_ble_valid_record(record, sizeof(record)));
    record[WBLP_BLE_ADV_LENGTH] = WBLP_BLE_ADV_MAX + 1;
    assert(!wblp_ble_valid_record(record, sizeof(record)));

    uint8_t rows[3][WBLP_BLE_RECORD_SIZE] = {{0}};
    rows[0][WBLP_BLE_RSSI] = 127;
    rows[1][WBLP_BLE_RSSI] = (uint8_t)-70;
    rows[2][WBLP_BLE_RSSI] = (uint8_t)-32;
    bool connectable[] = {false, true, false};
    wblp_ble_rank_with_flags(rows, 3, connectable);
    assert(!connectable[0] && connectable[1] && !connectable[2]);
    assert(wblp_ble_rssi(rows[0][WBLP_BLE_RSSI]) == -32);
    assert(wblp_ble_rssi(rows[1][WBLP_BLE_RSSI]) == -70);
    assert(rows[2][WBLP_BLE_RSSI] == 127 && rows[2][WBLP_BLE_INDEX] == 2);
}

static void test_network_payloads(void) {
    uint8_t connect[] = {0x12, 2, 3, 4, 5, 6, WBLP_WIFI_AUTH_WPA2, 1, 8,
                         'N', 'p', 'a', 's', 's', 'w', 'o', 'r', 'd'};
    assert(wblp_net_valid_connect(connect, sizeof(connect)));
    assert(!wblp_net_valid_connect(connect, sizeof(connect) - 1));
    connect[6] = WBLP_WIFI_AUTH_ENTERPRISE;
    assert(!wblp_net_valid_connect(connect, sizeof(connect)));
    connect[6] = WBLP_WIFI_AUTH_WPA3;
    connect[10] = 0x07;
    assert(!wblp_net_valid_connect(connect, sizeof(connect)));
    connect[6] = WBLP_WIFI_AUTH_OPEN;
    connect[WBLP_NET_PASSWORD_LEN] = 0;
    assert(!wblp_net_valid_connect(connect, sizeof(connect)));
    assert(wblp_net_valid_connect(connect, WBLP_NET_CONNECT_HEADER + 1));
    uint8_t state[WBLP_NET_STATE_LEN] = {WBLP_NET_CONNECTED};
    state[WBLP_NET_GATEWAY_OFFSET] = 192;
    assert(!wblp_net_valid_state(state, sizeof(state)));
    state[WBLP_NET_IP_OFFSET] = 192;
    assert(wblp_net_valid_state(state, sizeof(state)));
    wblp_clear_secret(connect, sizeof(connect));
    for(size_t i = 0; i < sizeof(connect); ++i) assert(connect[i] == 0);
}

static void test_range(void) {
    const uint8_t local[] = {192, 168, 1, 129}, mask[] = {255, 255, 255, 224};
    const uint8_t target[] = {192, 168, 1, 130}, beyond[] = {192, 168, 1, 160};
    const uint8_t network[] = {192, 168, 1, 128}, broadcast[] = {192, 168, 1, 159};
    const uint8_t invalid_mask[] = {255, 255, 254, 128};
    assert(wblp_range_target(local, mask, target));
    assert(!wblp_range_target(local, mask, local));
    assert(!wblp_range_target(local, mask, beyond));
    assert(!wblp_range_target(local, mask, network));
    assert(!wblp_range_target(local, mask, broadcast));
    assert(!wblp_range_target(local, invalid_mask, target));
    uint8_t result[WBLP_RANGE_SIZE] = {WBLP_RANGE_RUNNING, 1, 192, 168, 1, 128, 2};
    assert(!wblp_range_valid(result, sizeof(result)));
    result[1] = 2;
    assert(wblp_range_valid(result, sizeof(result)));
}

int main(void) {
    test_range();
    test_network_payloads();
    test_ble_advertising();
    test_wifi_payloads();
    assert(wblp_crc((const uint8_t*)"123456789", 9) == 0x29b1);
    WblpDecoder decoder = {0};
    WblpFrame frame;
    uint8_t out[WBLP_WIRE], data[WBLP_MAX];
    memset(data, 0x7e, sizeof(data));
    data[0] = 0x7d;

    size_t size = wblp_encode(out, WBLP_INFO, 0x1234, data, sizeof(data));
    assert(out[6] == 0x34 && out[7] == 0x12);
    assert(feed(&decoder, out, size - 1, &frame) == 0);
    assert(feed(&decoder, out + size - 1, 1, &frame) == 1);
    assert(frame.version == WBLP_VERSION && frame.type == WBLP_INFO);
    assert(frame.sequence == 0x1234 && frame.size == sizeof(data));
    assert(memcmp(frame.payload, data, sizeof(data)) == 0);

    assert(decoder.crc_errors == 0);
    out[4] ^= 1;
    assert(feed(&decoder, out, size, &frame) == 0);
    assert(decoder.crc_errors == 1);
    const uint8_t invalid_escape[] = {0x7e, 0x7d, 0x11};
    assert(feed(&decoder, invalid_escape, sizeof(invalid_escape), &frame) == 0);
    assert(wblp_encode(out, WBLP_INFO, 0, data, WBLP_MAX + 1) == 0);
    assert(wblp_encode(out, WBLP_INFO, 0, NULL, 1) == 0);

    size = wblp_encode(out, WBLP_PING, 7, NULL, 0);
    uint8_t oversized[WBLP_BODY + 1] = {0};
    assert(feed(&decoder, out, 4, &frame) == 0);
    assert(feed(&decoder, oversized, sizeof(oversized), &frame) == 0);
    assert(feed(&decoder, out, size, &frame) == 1);
    assert(decoder.crc_errors == 1);
    assert(frame.type == WBLP_PING && frame.sequence == 7 && frame.size == 0);
    return 0;
}
