#include "ble_scan.h"
#include "wblp_wifi.h"
#include "wblp_network.h"
#include <Arduino.h>
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>

namespace {
enum class Phase { Idle, SettingParameters, ParametersReady, Scanning, Complete, Failed };
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Phase phase = Phase::Idle;
uint8_t scanState = WBLP_WIFI_IDLE;
uint8_t records[WBLP_BLE_MAX][WBLP_BLE_RECORD_SIZE];
bool connectable[WBLP_BLE_MAX];
uint8_t recordCount = 0;
uint32_t startTime = 0;

enum class GattPhase { Idle, Registering, OpenReady, Opening, Discovering, SearchReady, Searching, Complete, Reading, ReadComplete, Failed };
GattPhase gattPhase = GattPhase::Idle;
uint8_t gattState = WBLP_WIFI_IDLE;
uint8_t services[WBLP_BLE_GATT_MAX][WBLP_BLE_GATT_RECORD_SIZE];
uint8_t serviceCount = 0;
struct ServiceRange {
    uint16_t start, end;
};
ServiceRange ranges[WBLP_BLE_GATT_MAX];
struct CharacteristicList {
    uint8_t records[WBLP_BLE_CHAR_MAX][WBLP_BLE_CHAR_RECORD_SIZE];
    uint16_t handles[WBLP_BLE_CHAR_MAX];
    uint8_t count;
    bool readable, truncated;
};
CharacteristicList characteristics[WBLP_BLE_GATT_MAX];
bool truncated = false;
esp_bd_addr_t target;
esp_ble_addr_type_t targetType;
esp_gatt_if_t client = ESP_GATT_IF_NONE;
uint16_t connection = 0;
uint32_t gattStart = 0;
uint8_t readState = WBLP_WIFI_IDLE;
uint8_t readService, readIndex, valueLength;
uint8_t value[WBLP_BLE_READ_MAX];
bool readingValue = false, readServiceMatched = false;

bool validUuid(const esp_bt_uuid_t& uuid) {
    return uuid.len == 2 || uuid.len == 4 || uuid.len == 16;
}

void writeUuid(uint8_t* out, const esp_bt_uuid_t& uuid) {
    if(uuid.len == 16) {
        memcpy(out, uuid.uuid.uuid128, 16);
    } else {
        const uint32_t value = uuid.len == 2 ? uuid.uuid.uuid16 : uuid.uuid.uuid32;
        for(uint8_t i = 0; i < uuid.len; ++i) out[i] = static_cast<uint8_t>(value >> (8 * i));
    }
}

void cacheCharacteristics(esp_gatt_if_t interface, uint16_t id) {
    esp_gattc_char_elem_t entries[WBLP_BLE_CHAR_MAX + 1];
    for(uint8_t service = 0; service < serviceCount; ++service) {
        auto& list = characteristics[service];
        list.count = 0;
        list.truncated = false;
        uint16_t count = WBLP_BLE_CHAR_MAX + 1;
        const auto& range = ranges[service];
        if(range.start == range.end) {
            list.readable = true;
            continue;
        }
        const auto status = esp_ble_gattc_get_all_char(
            interface, id, range.start, range.end, entries, &count, 0);
        list.readable = status == ESP_GATT_OK || status == ESP_GATT_NOT_FOUND;
        if(status != ESP_GATT_OK) continue;
        list.truncated = count > WBLP_BLE_CHAR_MAX;
        for(uint8_t i = 0; i < count && i < WBLP_BLE_CHAR_MAX; ++i) {
            const auto& item = entries[i];
            if(!validUuid(item.uuid)) continue;
            uint8_t* out = list.records[list.count];
            memset(out, 0, WBLP_BLE_CHAR_RECORD_SIZE);
            out[0] = service;
            list.handles[list.count] = item.char_handle;
            out[1] = list.count++;
            out[2] = item.uuid.len;
            out[WBLP_BLE_CHAR_PROPERTIES] = item.properties;
            writeUuid(out + WBLP_BLE_CHAR_UUID, item.uuid);
        }
    }
}

bool uuidMatches(const uint8_t* expected, uint8_t size, const esp_bt_uuid_t& uuid) {
    if(size != uuid.len || !validUuid(uuid)) return false;
    uint8_t actual[16];
    writeUuid(actual, uuid);
    return memcmp(expected, actual, size) == 0;
}

bool verifiedReadHandle(esp_gatt_if_t interface, uint16_t id) {
    if(!readServiceMatched) return false;
    const auto& range = ranges[readService];
    const auto& list = characteristics[readService];
    const uint8_t* expected = list.records[readIndex];
    esp_gattc_char_elem_t entries[WBLP_BLE_CHAR_MAX];
    uint16_t count = WBLP_BLE_CHAR_MAX;
    if(esp_ble_gattc_get_all_char(interface, id, range.start, range.end, entries, &count, 0) != ESP_GATT_OK)
        return false;
    for(uint8_t i = 0; i < count && i < WBLP_BLE_CHAR_MAX; ++i) {
        const auto& item = entries[i];
        if(item.char_handle == list.handles[readIndex] && (item.properties & WBLP_BLE_CHAR_READ) &&
           uuidMatches(expected + WBLP_BLE_CHAR_UUID, expected[2], item.uuid)) return true;
    }
    return false;
}

void gattEvent(esp_gattc_cb_event_t event, esp_gatt_if_t interface, esp_ble_gattc_cb_param_t* data) {
    portENTER_CRITICAL(&lock);
    if(event == ESP_GATTC_REG_EVT && gattPhase == GattPhase::Registering && data->reg.app_id == 0) {
        client = interface;
        gattPhase = data->reg.status == ESP_GATT_OK ? GattPhase::OpenReady : GattPhase::Failed;
    } else if(event == ESP_GATTC_OPEN_EVT && interface == client && gattPhase == GattPhase::Opening) {
        connection = data->open.conn_id;
        gattPhase = data->open.status == ESP_GATT_OK ? GattPhase::Discovering : GattPhase::Failed;
    } else if(event == ESP_GATTC_DIS_SRVC_CMPL_EVT && interface == client &&
              (gattPhase == GattPhase::Opening ||
               (gattPhase == GattPhase::Discovering && data->dis_srvc_cmpl.conn_id == connection))) {
        // Bluedroid starts auto-discovery before reporting OPEN. An immediate discovery
        // failure can arrive first. Search the service cache only after discovery succeeds.
        connection = data->dis_srvc_cmpl.conn_id;
        gattPhase = data->dis_srvc_cmpl.status == ESP_GATT_OK ?
                        GattPhase::SearchReady : GattPhase::Failed;
    } else if(event == ESP_GATTC_SEARCH_RES_EVT && interface == client &&
              gattPhase == GattPhase::Searching && data->search_res.conn_id == connection) {
        const auto& uuid = data->search_res.srvc_id.uuid;
        if(readingValue) {
            const auto& range = ranges[readService];
            const uint8_t* expected = services[readService];
            if(range.start == data->search_res.start_handle && range.end == data->search_res.end_handle &&
               expected[WBLP_BLE_GATT_PRIMARY] == data->search_res.is_primary &&
               uuidMatches(expected + WBLP_BLE_GATT_UUID, expected[1], uuid)) readServiceMatched = true;
        } else if(validUuid(uuid)) {
            if(serviceCount == WBLP_BLE_GATT_MAX) {
                truncated = true;
            } else {
                uint8_t* entry = services[serviceCount];
                memset(entry, 0, WBLP_BLE_GATT_RECORD_SIZE);
                ranges[serviceCount] = {data->search_res.start_handle, data->search_res.end_handle};
                entry[0] = serviceCount++;
                entry[1] = uuid.len;
                writeUuid(entry + WBLP_BLE_GATT_UUID, uuid);
                entry[WBLP_BLE_GATT_PRIMARY] = data->search_res.is_primary;
            }
        }
    } else if(event == ESP_GATTC_SEARCH_CMPL_EVT && interface == client &&
              gattPhase == GattPhase::Searching && data->search_cmpl.conn_id == connection) {
        gattPhase = data->search_cmpl.status == ESP_GATT_OK ? GattPhase::Complete : GattPhase::Failed;
    } else if(event == ESP_GATTC_READ_CHAR_EVT && interface == client && gattPhase == GattPhase::Reading &&
              data->read.conn_id == connection && data->read.handle == characteristics[readService].handles[readIndex]) {
        if(data->read.status == ESP_GATT_OK && data->read.value_len <= sizeof(value) &&
           (!data->read.value_len || data->read.value)) {
            valueLength = data->read.value_len;
            if(valueLength) memcpy(value, data->read.value, valueLength);
            gattPhase = GattPhase::ReadComplete;
        } else {
            gattPhase = GattPhase::Failed;
        }
    } else if(event == ESP_GATTC_DISCONNECT_EVT && (interface == client || interface == ESP_GATT_IF_NONE) &&
              gattPhase != GattPhase::Idle && gattPhase != GattPhase::Complete &&
              gattPhase != GattPhase::ReadComplete) {
        gattPhase = GattPhase::Failed;
    }
    portEXIT_CRITICAL(&lock);
}

bool initRadio() {
    esp_bt_controller_config_t config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    return esp_bt_controller_init(&config) == ESP_OK &&
           esp_bt_controller_enable(ESP_BT_MODE_BLE) == ESP_OK &&
           esp_bluedroid_init() == ESP_OK && esp_bluedroid_enable() == ESP_OK;
}

void gattGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* data) {
    if(event != ESP_GAP_BLE_SEC_REQ_EVT && event != ESP_GAP_BLE_PASSKEY_REQ_EVT &&
       event != ESP_GAP_BLE_NC_REQ_EVT && event != ESP_GAP_BLE_PASSKEY_NOTIF_EVT &&
       event != ESP_GAP_BLE_AUTH_CMPL_EVT) return;

    portENTER_CRITICAL(&lock);
    if(gattPhase != GattPhase::Idle) gattPhase = GattPhase::Failed;
    portEXIT_CRITICAL(&lock);

    if(event == ESP_GAP_BLE_SEC_REQ_EVT)
        esp_ble_gap_security_rsp(data->ble_security.ble_req.bd_addr, false);
    else if(event == ESP_GAP_BLE_PASSKEY_REQ_EVT)
        esp_ble_passkey_reply(data->ble_security.ble_req.bd_addr, false, 0);
    else if(event == ESP_GAP_BLE_NC_REQ_EVT)
        esp_ble_confirm_reply(data->ble_security.key_notif.bd_addr, false);
}

void gapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* data) {
    portENTER_CRITICAL(&lock);
    if(event == ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT && phase == Phase::SettingParameters) {
        phase = data->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS ?
                    Phase::ParametersReady : Phase::Failed;
    } else if(event == ESP_GAP_BLE_SCAN_START_COMPLETE_EVT && phase == Phase::Scanning &&
              data->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
        phase = Phase::Failed;
    } else if(event == ESP_GAP_BLE_SCAN_RESULT_EVT && phase == Phase::Scanning) {
        const auto& result = data->scan_rst;
        if(result.search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
            phase = Phase::Complete;
        } else if(result.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT && result.adv_data_len) {
            uint8_t index = 0;
            while(index < recordCount &&
                  (records[index][WBLP_BLE_ADDRESS_TYPE] != result.ble_addr_type ||
                   memcmp(records[index] + WBLP_BLE_ADDRESS, result.bda, 6) != 0)) ++index;
            if(index < WBLP_BLE_MAX && result.adv_data_len <= WBLP_BLE_ADV_MAX) {
                uint8_t* entry = records[index];
                if(index == recordCount) {
                    ++recordCount;
                    connectable[index] = false;
                }
                if(result.ble_evt_type == ESP_BLE_EVT_CONN_ADV ||
                   result.ble_evt_type == ESP_BLE_EVT_CONN_DIR_ADV) connectable[index] = true;
                memset(entry, 0, WBLP_BLE_RECORD_SIZE);
                entry[WBLP_BLE_INDEX] = index;
                memcpy(entry + WBLP_BLE_ADDRESS, result.bda, 6);
                entry[WBLP_BLE_ADDRESS_TYPE] = result.ble_addr_type;
                entry[WBLP_BLE_RSSI] = static_cast<uint8_t>(result.rssi);
                entry[WBLP_BLE_ADV_LENGTH] = result.adv_data_len;
                memcpy(entry + WBLP_BLE_ADV, result.ble_adv, result.adv_data_len);
            }
        }
    }
    portEXIT_CRITICAL(&lock);
}

GattPhase releaseRadio(bool clear) {
    portENTER_CRITICAL(&lock);
    const bool scanning = phase == Phase::Scanning;
    const GattPhase prior = gattPhase;
    phase = Phase::Idle;
    gattPhase = GattPhase::Idle;
    if(clear) recordCount = 0;
    portEXIT_CRITICAL(&lock);

    if(esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) {
        if(scanning) esp_ble_gap_stop_scanning();
        esp_bluedroid_disable();
    }
    if(esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) esp_bluedroid_deinit();
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED)
        esp_bt_controller_disable();
    if(esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED)
        esp_bt_controller_deinit();
    return prior;
}

bool beginGatt(bool read) {
    if(!initRadio() || esp_ble_gap_register_callback(gattGapEvent) != ESP_OK ||
       esp_ble_gattc_register_callback(gattEvent) != ESP_OK || (read && esp_ble_get_bond_device_num() != 0)) {
        releaseRadio(false);
        return false;
    }
    portENTER_CRITICAL(&lock);
    readingValue = read;
    readServiceMatched = false;
    gattPhase = GattPhase::Registering;
    portEXIT_CRITICAL(&lock);
    if(esp_ble_gattc_app_register(0) != ESP_OK) {
        releaseRadio(false);
        return false;
    }
    gattStart = millis();
    return true;
}

void clearValue() {
    valueLength = 0;
    wblp_clear_secret(value, sizeof(value));
}

}

namespace ble_scan {
void start() {
    if(scanState == WBLP_WIFI_RUNNING) return;
    stop();
    scanState = WBLP_WIFI_FAILED;
    if(!inactive() || !initRadio() ||
       esp_ble_gap_register_callback(gapEvent) != ESP_OK) {
        releaseRadio(true);
        return;
    }

    esp_ble_scan_params_t params{};
    params.scan_type = BLE_SCAN_TYPE_PASSIVE;
    params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
    params.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
    params.scan_interval = 160;
    params.scan_window = 80;
    params.scan_duplicate = BLE_SCAN_DUPLICATE_ENABLE;
    portENTER_CRITICAL(&lock);
    phase = Phase::SettingParameters;
    portEXIT_CRITICAL(&lock);
    if(esp_ble_gap_set_scan_params(&params) != ESP_OK) {
        releaseRadio(true);
        return;
    }
    startTime = millis();
    scanState = WBLP_WIFI_RUNNING;
}

void stop() {
    releaseRadio(true);
    scanState = WBLP_WIFI_IDLE;
    gattState = WBLP_WIFI_IDLE;
    readState = WBLP_WIFI_IDLE;
    clearValue();
}

bool inactive() {
    return esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE;
}

void update() {
    if(scanState != WBLP_WIFI_RUNNING) return;
    portENTER_CRITICAL(&lock);
    const Phase current = phase;
    if(current == Phase::ParametersReady) phase = Phase::Scanning;
    portEXIT_CRITICAL(&lock);

    if(current == Phase::Complete) {
        releaseRadio(false);
        wblp_ble_rank_with_flags(records, recordCount, connectable);
        scanState = inactive() ? WBLP_WIFI_READY : WBLP_WIFI_FAILED;
    } else if(current == Phase::Failed || millis() - startTime >= 9000 ||
              (current == Phase::ParametersReady && esp_ble_gap_start_scanning(5) != ESP_OK)) {
        releaseRadio(true);
        scanState = WBLP_WIFI_FAILED;
    }
}

uint8_t state() { return scanState; }
uint8_t count() { return scanState == WBLP_WIFI_READY ? recordCount : 0; }

bool record(uint8_t index, uint8_t (&out)[WBLP_BLE_RECORD_SIZE]) {
    if(index >= count()) return false;
    memcpy(out, records[index], sizeof(out));
    return true;
}
}

namespace ble_gatt {
void start(uint8_t index) {
    if(gattState == WBLP_WIFI_RUNNING || readState == WBLP_WIFI_RUNNING) return;
    gattState = WBLP_WIFI_FAILED;
    read_stop();
    uint8_t selected[WBLP_BLE_RECORD_SIZE];
    if(!ble_scan::inactive() || !ble_scan::record(index, selected) || !connectable[index] ||
       selected[WBLP_BLE_ADDRESS_TYPE] > BLE_ADDR_TYPE_RPA_RANDOM) return;
    memcpy(target, selected + WBLP_BLE_ADDRESS, sizeof(target));
    targetType = static_cast<esp_ble_addr_type_t>(selected[WBLP_BLE_ADDRESS_TYPE]);
    serviceCount = 0;
    truncated = false;
    if(beginGatt(false)) gattState = WBLP_WIFI_RUNNING;
}

void stop() {
    if(scanState == WBLP_WIFI_READY && !ble_scan::inactive()) releaseRadio(false);
    gattState = WBLP_WIFI_IDLE;
    readState = WBLP_WIFI_IDLE;
    clearValue();
}

void update() {
    const bool read = readState == WBLP_WIFI_RUNNING;
    if(gattState != WBLP_WIFI_RUNNING && !read) return;
    portENTER_CRITICAL(&lock);
    const GattPhase current = gattPhase;
    const esp_gatt_if_t interface = client;
    const uint16_t id = connection;
    if(current == GattPhase::OpenReady) gattPhase = GattPhase::Opening;
    if(current == GattPhase::SearchReady) gattPhase = GattPhase::Searching;
    portEXIT_CRITICAL(&lock);

    if(current == GattPhase::Complete && read && millis() - gattStart < 12000) {
        if(verifiedReadHandle(interface, id)) {
            portENTER_CRITICAL(&lock);
            const bool verified = gattPhase == GattPhase::Complete;
            if(verified) gattPhase = GattPhase::Reading;
            portEXIT_CRITICAL(&lock);
            if(verified && esp_ble_gattc_read_char(interface, id, characteristics[readService].handles[readIndex],
                                                  ESP_GATT_AUTH_REQ_NONE) == ESP_OK) return;
        }
        releaseRadio(false);
        clearValue();
        readState = WBLP_WIFI_FAILED;
    } else if((current == GattPhase::Complete && !read) || current == GattPhase::ReadComplete) {
        if(!read) cacheCharacteristics(interface, id);
        esp_ble_gattc_close(interface, id);
        const bool complete = releaseRadio(false) == current;
        const uint8_t state = complete && ble_scan::inactive() ? WBLP_WIFI_READY : WBLP_WIFI_FAILED;
        if(read) {
            if(state != WBLP_WIFI_READY) clearValue();
            readState = state;
        } else {
            gattState = state;
        }
    } else if(current == GattPhase::Failed || millis() - gattStart >= 12000 ||
              (current == GattPhase::OpenReady &&
               esp_ble_gattc_open(interface, target, targetType, true) != ESP_OK) ||
              (current == GattPhase::SearchReady &&
               esp_ble_gattc_search_service(interface, id, nullptr) != ESP_OK)) {
        releaseRadio(false);
        if(read) {
            clearValue();
            readState = WBLP_WIFI_FAILED;
        } else {
            gattState = WBLP_WIFI_FAILED;
        }
    }
}

void snapshot(uint8_t (&out)[WBLP_BLE_GATT_STATE_SIZE]) {
    out[0] = gattState;
    out[1] = gattState == WBLP_WIFI_READY ? serviceCount : 0;
    out[2] = gattState == WBLP_WIFI_READY && truncated;
}

bool record(uint8_t index, uint8_t (&out)[WBLP_BLE_GATT_RECORD_SIZE]) {
    if(gattState != WBLP_WIFI_READY || index >= serviceCount) return false;
    memcpy(out, services[index], sizeof(out));
    return true;
}

void characteristic_state(uint8_t service, uint8_t (&out)[WBLP_BLE_CHAR_STATE_SIZE]) {
    out[0] = service;
    out[1] = gattState;
    out[2] = out[3] = 0;
    if(gattState != WBLP_WIFI_READY) return;
    if(service >= serviceCount || !characteristics[service].readable) {
        out[1] = WBLP_WIFI_FAILED;
        return;
    }
    out[2] = characteristics[service].count;
    out[3] = characteristics[service].truncated;
}

bool characteristic_record(
    uint8_t service, uint8_t index, uint8_t (&out)[WBLP_BLE_CHAR_RECORD_SIZE]) {
    if(gattState != WBLP_WIFI_READY || service >= serviceCount) return false;
    const auto& list = characteristics[service];
    if(!list.readable || index >= list.count) return false;
    memcpy(out, list.records[index], sizeof(out));
    return true;
}

void read_start(uint8_t service, uint8_t index) {
    if(readState == WBLP_WIFI_RUNNING) return;
    clearValue();
    readState = WBLP_WIFI_FAILED;
    if(!ble_scan::inactive() || gattState != WBLP_WIFI_READY || service >= serviceCount) return;
    const auto& list = characteristics[service];
    if(!list.readable || index >= list.count || !(list.records[index][WBLP_BLE_CHAR_PROPERTIES] & WBLP_BLE_CHAR_READ))
        return;
    readService = service;
    readIndex = index;
    if(beginGatt(true)) readState = WBLP_WIFI_RUNNING;
}

void read_stop() {
    if(readState == WBLP_WIFI_RUNNING) releaseRadio(false);
    readState = WBLP_WIFI_IDLE;
    clearValue();
}

uint8_t read_snapshot(uint8_t (&out)[WBLP_BLE_READ_RESULT_MAX]) {
    out[0] = readState;
    out[1] = readState == WBLP_WIFI_READY ? valueLength : 0;
    memcpy(out + WBLP_BLE_READ_HEADER, value, out[1]);
    return WBLP_BLE_READ_HEADER + out[1];
}

}
