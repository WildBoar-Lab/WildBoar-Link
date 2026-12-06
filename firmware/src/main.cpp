#include <Arduino.h>
#include "link_board.h"
#include "ble_scan.h"
#include "network_station.h"
#include "network_diagnostics.h"
#include "mdns_discovery.h"
#include "module_diagnostics.h"
#include "wblp.h"
#include "wifi_scan.h"

namespace {
HardwareSerial uart(1);
WblpDecoder decoder{};
uint8_t wire[WBLP_WIRE];
bool session = false;
uint32_t lastRequest = 0;
module_diagnostics::Counters counters{};

void reply(uint8_t type, uint16_t seq, const uint8_t* data = nullptr, uint16_t size = 0) {
    const size_t count = wblp_encode(wire, type, seq, data, size);
    counters.txBytes += static_cast<uint32_t>(uart.write(wire, count));
}

void fullWifiState(uint16_t sequence) {
    const uint16_t count = wifi_scan::retained(), total = wifi_scan::detected();
    const uint8_t data[] = {wifi_scan::state(), static_cast<uint8_t>(count),
                            static_cast<uint8_t>(count >> 8), static_cast<uint8_t>(total),
                            static_cast<uint8_t>(total >> 8)};
    reply(WBLP_WIFI_FULL_STATE, sequence, data, sizeof(data));
}

void dispatch(const WblpFrame& frame) {
    const uint16_t size = (frame.type == WBLP_WIFI_FULL_ITEM || frame.type == WBLP_BLE_CHAR_ITEM ||
                           frame.type == WBLP_BLE_READ_START) ? 2 :
        (frame.type == WBLP_WIFI_ITEM || frame.type == WBLP_BLE_ITEM ||
         frame.type == WBLP_MDNS_START || frame.type == WBLP_MDNS_ITEM ||
         frame.type == WBLP_BLE_GATT_START || frame.type == WBLP_BLE_GATT_ITEM ||
         frame.type == WBLP_BLE_CHAR_STATUS || frame.type == WBLP_RANGE_START ? 1 : 0);
    if(frame.version != WBLP_VERSION ||
       (frame.type != WBLP_NET_CONNECT && frame.type != WBLP_NET_DNS_LOOKUP &&
        frame.type != WBLP_NET_TCP_CHECK && frame.type != WBLP_NET_HTTP_HEAD && frame.type != WBLP_NET_HTTPS_HEAD &&
        frame.type != WBLP_NET_HTTP_GET && frame.type != WBLP_NET_HTTPS_GET &&
        frame.type != WBLP_NET_HTTP_PREVIEW_START && frame.type != WBLP_NET_HTTPS_POST && frame.size != size)) return;
    if(frame.type == WBLP_HELLO) {
        ++counters.hello;
        module_diagnostics::identify_stop();
        wifi_scan::stop();
        ble_scan::stop();
        network_diagnostics::cancel();
        mdns_discovery::stop();
        network_station::stop();
        session = true;
        lastRequest = millis();
        reply(WBLP_HELLO_ACK, frame.sequence);
        return;
    }
    if(!session) return;

    switch(frame.type) {
    case WBLP_PING:
        lastRequest = millis();
        reply(WBLP_PONG, frame.sequence);
        break;
    case WBLP_GET_INFO: {
        lastRequest = millis();
        uint8_t info[WBLP_INFO_SIZE];
        wblp_put32(info, ESP.getFlashChipSize());
        wblp_put32(info + 4, ESP.getPsramSize());
        wblp_put32(info + 8, ESP.getFreeHeap());
        wblp_put32(info + 12, module_diagnostics::uptime_seconds());
        reply(WBLP_INFO, frame.sequence, info, sizeof(info));
        break;
    }
    case WBLP_GET_CAPS: {
        lastRequest = millis();
        const uint8_t caps = WBLP_CAP_WIFI | WBLP_CAP_BLE | WBLP_CAP_WIFI_FULL | WBLP_CAP_NETWORK | WBLP_CAP_DIAGNOSTICS | WBLP_CAP_TCP | WBLP_CAP_HTTP | WBLP_CAP_HTTPS;
        reply(WBLP_CAPS, frame.sequence, &caps, 1);
        break;
    }
    case WBLP_GET_EXTRA_CAPS: {
        lastRequest = millis();
        const uint8_t caps = WBLP_EXTRA_MDNS | WBLP_EXTRA_HARDWARE | WBLP_EXTRA_BLE_GATT | WBLP_EXTRA_BLE_CHAR | WBLP_EXTRA_BLE_READ | (LinkHasRgbLed ? WBLP_EXTRA_LED : 0) | WBLP_EXTRA_HTTP_GET | WBLP_EXTRA_HTTP_PATH;
        reply(WBLP_EXTRA_CAPS, frame.sequence, &caps, 1);
        break;
    }
    case WBLP_HW_STATUS: {
        lastRequest = millis();
        uint8_t active = 0;
        if(!wifi_scan::inactive()) active |= WBLP_HW_WIFI_ACTIVE;
        if(!ble_scan::inactive()) active |= WBLP_HW_BLE_ACTIVE;
        if(!network_station::inactive()) active |= WBLP_HW_NETWORK_ACTIVE;
        uint8_t data[WBLP_HW_STATUS_LEN];
        module_diagnostics::status(data, counters, decoder.crc_errors, active);
        reply(WBLP_HW_STATUS_RESULT, frame.sequence, data, sizeof(data));
        break;
    }
    case WBLP_HW_IDENTIFY:
        lastRequest = millis();
        module_diagnostics::identify_start();
        reply(WBLP_HW_IDENTIFY_ACK, frame.sequence);
        break;
    case WBLP_HW_TEST: {
        lastRequest = millis();
        uint8_t data[WBLP_HW_TEST_LEN];
        module_diagnostics::test(data);
        reply(WBLP_HW_TEST_RESULT, frame.sequence, data, sizeof(data));
        break;
    }
    case WBLP_WIFI_START:
    case WBLP_WIFI_STATUS:
    case WBLP_WIFI_STOP: {
        lastRequest = millis();
        if(frame.type == WBLP_WIFI_START) {
            ble_scan::stop();
            if(!ble_scan::inactive() || !network_station::inactive()) {
                const uint8_t failed[] = {WBLP_WIFI_FAILED, 0};
                reply(WBLP_WIFI_STATE, frame.sequence, failed, sizeof(failed));
                break;
            }
            wifi_scan::start();
        }
        if(frame.type == WBLP_WIFI_STOP) wifi_scan::stop();
        const uint8_t state[] = {wifi_scan::state(), wifi_scan::count()};
        reply(WBLP_WIFI_STATE, frame.sequence, state, sizeof(state));
        break;
    }
    case WBLP_WIFI_ITEM: {
        lastRequest = millis();
        uint8_t item[WBLP_WIFI_RECORD_SIZE];
        if(wifi_scan::record(frame.payload[0], item)) {
            reply(WBLP_WIFI_RECORD, frame.sequence, item, sizeof(item));
        } else {
            const uint8_t state[] = {wifi_scan::state(), wifi_scan::count()};
            reply(WBLP_WIFI_STATE, frame.sequence, state, sizeof(state));
        }
        break;
    }
    case WBLP_WIFI_FULL_STATUS:
        lastRequest = millis();
        fullWifiState(frame.sequence);
        break;
    case WBLP_WIFI_FULL_ITEM: {
        lastRequest = millis();
        uint8_t item[WBLP_WIFI_FULL_RECORD_SIZE];
        if(wifi_scan::full_record(wblp_u16(frame.payload), item)) {
            reply(WBLP_WIFI_FULL_RECORD, frame.sequence, item, sizeof(item));
        } else {
            fullWifiState(frame.sequence);
        }
        break;
    }
    case WBLP_BLE_START:
    case WBLP_BLE_STATUS:
    case WBLP_BLE_STOP: {
        lastRequest = millis();
        if(frame.type == WBLP_BLE_START) {
            wifi_scan::stop();
            if(!wifi_scan::inactive() || !network_station::inactive()) {
                const uint8_t failed[] = {WBLP_WIFI_FAILED, 0};
                reply(WBLP_BLE_STATE, frame.sequence, failed, sizeof(failed));
                break;
            }
            ble_scan::start();
        }
        if(frame.type == WBLP_BLE_STOP) ble_scan::stop();
        const uint8_t state[] = {ble_scan::state(), ble_scan::count()};
        reply(WBLP_BLE_STATE, frame.sequence, state, sizeof(state));
        break;
    }
    case WBLP_BLE_ITEM: {
        lastRequest = millis();
        uint8_t item[WBLP_BLE_RECORD_SIZE];
        if(ble_scan::record(frame.payload[0], item)) {
            reply(WBLP_BLE_RECORD, frame.sequence, item, sizeof(item));
        } else {
            const uint8_t state[] = {ble_scan::state(), ble_scan::count()};
            reply(WBLP_BLE_STATE, frame.sequence, state, sizeof(state));
        }
        break;
    }
    case WBLP_BLE_GATT_START:
    case WBLP_BLE_GATT_STATUS:
    case WBLP_BLE_GATT_STOP:
    case WBLP_BLE_GATT_ITEM: {
        lastRequest = millis();
        uint8_t state[WBLP_BLE_GATT_STATE_SIZE] = {WBLP_WIFI_FAILED};
        if(frame.type == WBLP_BLE_GATT_START && (!wifi_scan::inactive() || !network_station::inactive())) {
            reply(WBLP_BLE_GATT_STATE, frame.sequence, state, sizeof(state));
            break;
        }
        if(frame.type == WBLP_BLE_GATT_START) ble_gatt::start(frame.payload[0]);
        if(frame.type == WBLP_BLE_GATT_STOP) ble_gatt::stop();
        uint8_t item[WBLP_BLE_GATT_RECORD_SIZE];
        if(frame.type == WBLP_BLE_GATT_ITEM && ble_gatt::record(frame.payload[0], item)) {
            reply(WBLP_BLE_GATT_RECORD, frame.sequence, item, sizeof(item));
        } else {
            ble_gatt::snapshot(state);
            reply(WBLP_BLE_GATT_STATE, frame.sequence, state, sizeof(state));
        }
        break;
    }
    case WBLP_BLE_CHAR_STATUS:
    case WBLP_BLE_CHAR_ITEM: {
        lastRequest = millis();
        const uint8_t service = frame.payload[0];
        uint8_t item[WBLP_BLE_CHAR_RECORD_SIZE];
        if(frame.type == WBLP_BLE_CHAR_ITEM && ble_gatt::characteristic_record(service, frame.payload[1], item)) {
            reply(WBLP_BLE_CHAR_RECORD, frame.sequence, item, sizeof(item));
        } else {
            uint8_t state[WBLP_BLE_CHAR_STATE_SIZE];
            ble_gatt::characteristic_state(service, state);
            reply(WBLP_BLE_CHAR_STATE, frame.sequence, state, sizeof(state));
        }
        break;
    }
    case WBLP_BLE_READ_START:
    case WBLP_BLE_READ_STATUS:
    case WBLP_BLE_READ_STOP: {
        lastRequest = millis();
        uint8_t data[WBLP_BLE_READ_RESULT_MAX] = {WBLP_WIFI_FAILED, 0};
        if(frame.type == WBLP_BLE_READ_START) {
            if(!wifi_scan::inactive() || !network_station::inactive()) {
                reply(WBLP_BLE_READ_RESULT, frame.sequence, data, WBLP_BLE_READ_HEADER);
                break;
            }
            ble_gatt::read_start(frame.payload[0], frame.payload[1]);
        }
        if(frame.type == WBLP_BLE_READ_STOP) ble_gatt::read_stop();
        const uint8_t length = ble_gatt::read_snapshot(data);
        reply(WBLP_BLE_READ_RESULT, frame.sequence, data, length);
        wblp_clear_secret(data, sizeof(data));
        wblp_clear_secret(wire, sizeof(wire));
        break;
    }
    case WBLP_NET_CONNECT:
    case WBLP_NET_STATUS:
    case WBLP_NET_DISCONNECT: {
        lastRequest = millis();
        uint8_t data[WBLP_NET_STATE_LEN] = {};
        if(frame.type == WBLP_NET_CONNECT) {
            if(!wblp_net_valid_connect(frame.payload, frame.size)) {
                data[0] = WBLP_NET_BAD_REQUEST;
            } else {
                network_diagnostics::cancel();
                mdns_discovery::stop();
                wifi_scan::stop();
                ble_scan::stop();
                data[0] = wifi_scan::inactive() && ble_scan::inactive() ?
                              network_station::connect(frame.payload) : WBLP_NET_RADIO_BUSY;
            }
        } else {
            if(frame.type == WBLP_NET_DISCONNECT) {
                network_diagnostics::cancel();
                mdns_discovery::stop();
                network_station::stop();
            }
            network_station::snapshot(data);
        }
        reply(WBLP_NET_STATE, frame.sequence, data, sizeof(data));
        break;
    }
    case WBLP_RANGE_START:
    case WBLP_RANGE_STATUS:
    case WBLP_RANGE_STOP: {
        lastRequest = millis();
        if(frame.type == WBLP_RANGE_START) network_diagnostics::range_start(frame.payload[0]);
        if(frame.type == WBLP_RANGE_STOP) network_diagnostics::range_stop();
        uint8_t data[WBLP_RANGE_SIZE];
        network_diagnostics::range_snapshot(data);
        reply(WBLP_RANGE_RESULT, frame.sequence, data, sizeof(data));
        break;
    }
    case WBLP_NET_HTTP_PREVIEW: {
        lastRequest = millis();
        uint8_t data[WBLP_HTTP_PREVIEW_MAX];
        const size_t length = network_station::connected() ? network_diagnostics::take_preview(data) : 0;
        reply(WBLP_NET_HTTP_PREVIEW, frame.sequence, data, length);
        wblp_clear_secret(wire, sizeof(wire));
        wblp_clear_secret(data, sizeof(data));
        break;
    }
    case WBLP_NET_HTTP_LENGTH: {
        lastRequest = millis();
        uint8_t data[WBLP_HTTP_LENGTH_RESULT_LEN] = {};
        uint32_t length = 0;
        data[0] = network_diagnostics::content_length(length);
        wblp_put32(data + 1, length);
        reply(WBLP_NET_HTTP_LENGTH_RESULT, frame.sequence, data, sizeof(data));
        break;
    }
    case WBLP_NET_PING_GATEWAY:
    case WBLP_NET_DNS_LOOKUP:
    case WBLP_NET_DIAG_STATUS:
    case WBLP_NET_DIAG_CANCEL:
    case WBLP_NET_TCP_CHECK:
    case WBLP_NET_HTTP_HEAD:
    case WBLP_NET_HTTPS_HEAD:
    case WBLP_NET_HTTP_GET:
    case WBLP_NET_HTTPS_GET:
    case WBLP_NET_HTTP_PREVIEW_START:
    case WBLP_NET_HTTPS_POST: {
        lastRequest = millis();
        if(frame.type == WBLP_NET_DIAG_CANCEL) network_diagnostics::cancel();
        if(frame.type != WBLP_NET_DIAG_STATUS && frame.type != WBLP_NET_DIAG_CANCEL)
            mdns_discovery::stop();
        if(frame.type == WBLP_NET_PING_GATEWAY) {
            uint8_t gateway[4] = {};
            network_station::gateway_target(gateway);
            network_diagnostics::gateway(gateway);
        }
        if(frame.type == WBLP_NET_DNS_LOOKUP) {
            uint8_t link[WBLP_NET_STATE_LEN];
            network_station::snapshot(link);
            network_diagnostics::lookup(link + WBLP_NET_DNS_OFFSET, frame.payload, frame.size);
        }
        const bool tcp = frame.type == WBLP_NET_TCP_CHECK;
        const bool preview = frame.type == WBLP_NET_HTTP_PREVIEW_START;
        if(preview && (frame.size <= 1 || frame.payload[0] > 1)) return;
        const bool post = frame.type == WBLP_NET_HTTPS_POST;
        const bool secure = post || frame.type == WBLP_NET_HTTPS_HEAD || frame.type == WBLP_NET_HTTPS_GET ||
                            (preview && frame.payload[0]);
        const bool get = preview || frame.type == WBLP_NET_HTTP_GET || frame.type == WBLP_NET_HTTPS_GET;
        const bool http = frame.type == WBLP_NET_HTTP_HEAD || secure || get;
        const bool online = network_station::connected();
        if(tcp && online) network_diagnostics::tcp(frame.payload, frame.size);
        if(http && online)
            network_diagnostics::head(frame.payload + preview, frame.size - preview, secure, get, preview, post);
        uint8_t data[WBLP_DIAG_HTTP_RESULT_LEN] = {};
        size_t length;
        if((tcp || http) && !online) {
            data[0] = secure ? WBLP_DIAG_HTTPS : http ? WBLP_DIAG_HTTP : WBLP_DIAG_TCP;
            data[1] = WBLP_DIAG_UNAVAILABLE;
            length = http ? WBLP_DIAG_HTTP_RESULT_LEN : WBLP_DIAG_RESULT_LEN;
        } else {
            length = network_diagnostics::snapshot(data);
        }
        reply(WBLP_NET_DIAG_RESULT, frame.sequence, data, length);
        break;
    }
    case WBLP_MDNS_START:
    case WBLP_MDNS_STATUS:
    case WBLP_MDNS_STOP:
    case WBLP_MDNS_ITEM: {
        lastRequest = millis();
        if(frame.type == WBLP_MDNS_START) {
            network_diagnostics::cancel();
            mdns_discovery::start(frame.payload[0]);
        }
        if(frame.type == WBLP_MDNS_STOP) mdns_discovery::stop();
        uint8_t item[WBLP_MDNS_RECORD_SIZE];
        if(frame.type == WBLP_MDNS_ITEM && mdns_discovery::record(frame.payload[0], item)) {
            reply(WBLP_MDNS_RECORD, frame.sequence, item, sizeof(item));
        } else {
            uint8_t discovery[3];
            mdns_discovery::snapshot(discovery);
            reply(WBLP_MDNS_STATE, frame.sequence, discovery, sizeof(discovery));
        }
        break;
    }
    case WBLP_SHUTDOWN:
        module_diagnostics::identify_stop();
        wifi_scan::stop();
        ble_scan::stop();
        network_diagnostics::cancel();
        mdns_discovery::stop();
        network_station::stop();
        session = false;
        reply(WBLP_BYE, frame.sequence);
        break;
    }
}
}

void setup() {
    module_diagnostics::identify_init();
    uart.setRxBufferSize(WBLP_WIRE);
    uart.begin(WBLP_BAUD, SERIAL_8N1, LinkUartRx, LinkUartTx);
}

void loop() {
    if(session && millis() - lastRequest >= 4000) {
        ++counters.expiredSessions;
        module_diagnostics::identify_stop();
        wifi_scan::stop();
        ble_scan::stop();
        network_diagnostics::cancel();
        mdns_discovery::stop();
        network_station::stop();
        session = false;
    }
    module_diagnostics::identify_update();
    wifi_scan::update();
    ble_scan::update();
    ble_gatt::update();
    network_station::update();
    if(!network_station::connected()) network_diagnostics::cancel();
    network_diagnostics::update();
    mdns_discovery::update();
    for(size_t budget = 0; budget < 256 && uart.available(); ++budget) {
        const int byte = uart.read();
        if(byte < 0) break;
        ++counters.rxBytes;
        WblpFrame frame;
        if(wblp_feed(&decoder, static_cast<uint8_t>(byte), &frame)) {
            ++counters.rxFrames;
            dispatch(frame);
            if(frame.type == WBLP_NET_CONNECT)
                wblp_clear_secret(decoder.bytes, sizeof(decoder.bytes));
        }
    }
    delay(1);
}
