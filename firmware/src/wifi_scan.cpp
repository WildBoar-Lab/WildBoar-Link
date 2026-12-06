#include "wifi_scan.h"
#include "wifi_runtime.h"
#include <Arduino.h>
#include <atomic>
#include <esp_event.h>
#include <esp_heap_caps.h>
#include <esp_netif.h>
#include <esp_wifi.h>

namespace {
enum ScanEvent { Waiting, Succeeded, Failed };
std::atomic<unsigned> completed{Waiting};
esp_event_handler_instance_t handler = nullptr;
wifi_ap_record_t* records = nullptr;
uint8_t scanState = WBLP_WIFI_IDLE;
uint16_t recordCount = 0;
uint16_t detectedCount = 0;
uint32_t scanStarted = 0;
bool driverOn = false;
bool radioOn = false;

void onScan(void*, esp_event_base_t, int32_t, void* data) {
    auto* event = static_cast<wifi_event_sta_scan_done_t*>(data);
    completed.store(event && event->status == 0 ? Succeeded : Failed);
}

void releaseRadio(bool cancel) {
    if(handler) {
        esp_event_handler_instance_unregister(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, handler);
        handler = nullptr;
    }
    if(radioOn) {
        if(cancel) esp_wifi_scan_stop();
        if(esp_wifi_stop() == ESP_OK) radioOn = false;
    }
    if(driverOn) {
        if(esp_wifi_deinit() == ESP_OK) {
            driverOn = false;
            radioOn = false;
        }
    }
}

void clearRecords() {
    if(records) heap_caps_free(records);
    records = nullptr;
    recordCount = 0;
    detectedCount = 0;
}

bool collectRecords() {
    uint16_t available = 0;
    if(esp_wifi_scan_get_ap_num(&available) != ESP_OK) return false;
    detectedCount = available;
    if(!available) return true;

    constexpr uint32_t psram = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    constexpr uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    constexpr size_t internalReserve = 32 * 1024;
    const size_t bytes = sizeof(wifi_ap_record_t) * (size_t)available;
    records = static_cast<wifi_ap_record_t*>(heap_caps_malloc(bytes, psram));
    size_t capacity = available;
    if(!records) {
        const size_t internalFree = heap_caps_get_free_size(internal);
        const size_t usable = internalFree > internalReserve ? internalFree - internalReserve : 0;
        const size_t internalBlock = heap_caps_get_largest_free_block(internal);
        const size_t internalCapacity = (internalBlock < usable ? internalBlock : usable) /
                                        sizeof(wifi_ap_record_t);
        const size_t psramCapacity = heap_caps_get_largest_free_block(psram) /
                                     sizeof(wifi_ap_record_t);
        const bool preferPsram = psramCapacity >= internalCapacity;
        for(unsigned attempt = 0; attempt < 2 && !records; ++attempt) {
            const bool usePsram = attempt ? !preferPsram : preferPsram;
            capacity = usePsram ? psramCapacity : internalCapacity;
            if(capacity > available) capacity = available;
            if(capacity) {
                records = static_cast<wifi_ap_record_t*>(
                    heap_caps_malloc(capacity * sizeof(wifi_ap_record_t), usePsram ? psram : internal));
            }
        }
    }
    if(!records) {
        esp_wifi_clear_ap_list();
        return true;  // The detected count remains available even if no records fit.
    }

    recordCount = static_cast<uint16_t>(capacity);
    if(esp_wifi_scan_get_ap_records(&recordCount, records) == ESP_OK) return true;
    esp_wifi_clear_ap_list();
    clearRecords();
    return false;
}

uint8_t authMode(wifi_auth_mode_t auth) {
    switch(auth) {
    case WIFI_AUTH_OPEN: return WBLP_WIFI_AUTH_OPEN;
    case WIFI_AUTH_WEP: return WBLP_WIFI_AUTH_WEP;
    case WIFI_AUTH_WPA_PSK: return WBLP_WIFI_AUTH_WPA;
    case WIFI_AUTH_WPA2_PSK: return WBLP_WIFI_AUTH_WPA2;
    case WIFI_AUTH_WPA_WPA2_PSK: return WBLP_WIFI_AUTH_WPA_MIXED;
    case WIFI_AUTH_WPA2_ENTERPRISE: return WBLP_WIFI_AUTH_ENTERPRISE;
    case WIFI_AUTH_WPA3_PSK: return WBLP_WIFI_AUTH_WPA3;
    case WIFI_AUTH_WPA2_WPA3_PSK: return WBLP_WIFI_AUTH_WPA3_MIXED;
    case WIFI_AUTH_WPA3_ENT_192: return WBLP_WIFI_AUTH_WPA3_ENTERPRISE;
    default: return WBLP_WIFI_AUTH_UNKNOWN;
    }
}
}

namespace wifi_scan {
void start() {
    if(scanState == WBLP_WIFI_RUNNING) return;
    clearRecords();
    scanState = WBLP_WIFI_FAILED;
    if(!inactive()) {
        releaseRadio(false);
        if(!inactive()) return;
    }
    if(!wifi_runtime_ready()) return;

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;
    if(esp_wifi_init(&init) != ESP_OK) return;
    driverOn = true;
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
       esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        releaseRadio(false);
        return;
    }
    radioOn = true;

    completed.store(Waiting);
    if(esp_event_handler_instance_register(
           WIFI_EVENT, WIFI_EVENT_SCAN_DONE, onScan, nullptr, &handler) != ESP_OK) {
        releaseRadio(false);
        return;
    }
    wifi_scan_config_t config{};
    config.show_hidden = true;
    config.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    config.scan_time.passive = 240;
    if(esp_wifi_scan_start(&config, false) != ESP_OK) {
        releaseRadio(false);
        return;
    }
    scanStarted = millis();
    scanState = WBLP_WIFI_RUNNING;
}

void stop() {
    releaseRadio(scanState == WBLP_WIFI_RUNNING);
    clearRecords();
    scanState = WBLP_WIFI_IDLE;
}

bool inactive() { return !driverOn && !radioOn; }

void update() {
    if(scanState != WBLP_WIFI_RUNNING) return;
    const auto event = completed.load();
    if(event == Waiting && millis() - scanStarted < 9000) return;
    scanState = WBLP_WIFI_FAILED;
    if(event == Succeeded && collectRecords()) scanState = WBLP_WIFI_READY;
    releaseRadio(event == Waiting);
    if(!inactive()) {
        clearRecords();
        scanState = WBLP_WIFI_FAILED;
    }
}

uint8_t state() { return scanState; }
uint8_t count() { return recordCount > WBLP_WIFI_MAX ? WBLP_WIFI_MAX : recordCount; }
uint16_t retained() { return recordCount; }
uint16_t detected() { return detectedCount; }

static bool encodeRecord(uint16_t index, uint8_t* out) {
    if(scanState != WBLP_WIFI_READY || index >= recordCount) return false;
    const auto& ap = records[index];
    memset(out, 0, WBLP_WIFI_RECORD_SIZE);
    out[WBLP_WIFI_INDEX] = index;
    memcpy(out + WBLP_WIFI_BSSID, ap.bssid, 6);
    out[WBLP_WIFI_RSSI] = static_cast<uint8_t>(ap.rssi);
    out[WBLP_WIFI_CHANNEL] = ap.primary;
    out[WBLP_WIFI_AUTH] = authMode(ap.authmode);
    out[WBLP_WIFI_SSID_LENGTH] = strnlen(reinterpret_cast<const char*>(ap.ssid), WBLP_WIFI_SSID_MAX);
    memcpy(out + WBLP_WIFI_SSID, ap.ssid, out[WBLP_WIFI_SSID_LENGTH]);
    return true;
}

bool record(uint8_t index, uint8_t (&out)[WBLP_WIFI_RECORD_SIZE]) {
    return index < WBLP_WIFI_MAX && encodeRecord(index, out);
}

bool full_record(uint16_t index, uint8_t (&out)[WBLP_WIFI_FULL_RECORD_SIZE]) {
    if(!encodeRecord(index, out)) return false;
    out[WBLP_WIFI_FULL_INDEX_HIGH] = static_cast<uint8_t>(index >> 8);
    return true;
}
}
