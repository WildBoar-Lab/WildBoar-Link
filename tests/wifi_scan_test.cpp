#include "wifi_scan.h"
#include "esp_wifi.h"
#include "esp_heap_caps.h"
#include <cassert>
#include <cstdlib>

namespace {
uint32_t now;
bool driver, radio, scanning;
unsigned netifInitCalls, scanStarts, scansCancelled;
esp_event_handler_t callback;
uint16_t available = 300;
size_t psramBytes = 60000, internalBytes = 32000;
unsigned allocations, clearCalls;
}

size_t heap_caps_get_free_size(uint32_t caps) {
    return (caps & MALLOC_CAP_SPIRAM) ? psramBytes : internalBytes;
}

size_t heap_caps_get_largest_free_block(uint32_t caps) { return heap_caps_get_free_size(caps); }

void* heap_caps_malloc(size_t size, uint32_t caps) {
    if(size > heap_caps_get_free_size(caps)) return nullptr;
    ++allocations;
    return std::malloc(size);
}

void heap_caps_free(void* ptr) {
    assert(allocations);
    --allocations;
    std::free(ptr);
}

esp_err_t esp_wifi_clear_ap_list() {
    assert(radio && !scanning);
    ++clearCalls;
    return ESP_OK;
}

uint32_t millis() { return now; }
esp_err_t esp_netif_init() {
    assert(++netifInitCalls == 1);
    return ESP_OK;
}
esp_err_t esp_event_loop_create_default() { return ESP_OK; }

esp_err_t esp_event_handler_instance_register(
    esp_event_base_t, int32_t, esp_event_handler_t fn, void*, esp_event_handler_instance_t* handle) {
    assert(!callback && radio);
    callback = fn;
    *handle = &callback;
    return ESP_OK;
}

esp_err_t esp_event_handler_instance_unregister(
    esp_event_base_t, int32_t, esp_event_handler_instance_t handle) {
    assert(handle == &callback && callback);
    callback = nullptr;
    return ESP_OK;
}

esp_err_t esp_wifi_init(const wifi_init_config_t* cfg) {
    assert(!driver && !cfg->nvs_enable);
    driver = true;
    return ESP_OK;
}

esp_err_t esp_wifi_deinit() {
    assert(driver && !radio);
    driver = false;
    return ESP_OK;
}

esp_err_t esp_wifi_start() {
    assert(driver && !radio);
    radio = true;
    return ESP_OK;
}

esp_err_t esp_wifi_stop() {
    assert(driver && radio && !callback && !scanning);
    radio = false;
    return ESP_OK;
}

esp_err_t esp_wifi_set_storage(int mode) {
    assert(driver && mode == WIFI_STORAGE_RAM);
    return ESP_OK;
}

esp_err_t esp_wifi_set_mode(int mode) {
    assert(driver && mode == WIFI_MODE_STA);
    return ESP_OK;
}

esp_err_t esp_wifi_scan_start(const wifi_scan_config_t* cfg, bool blocking) {
    assert(radio && callback && !scanning && !blocking);
    assert(cfg->show_hidden && cfg->scan_type == WIFI_SCAN_TYPE_PASSIVE);
    scanning = true;
    ++scanStarts;
    return ESP_OK;
}

esp_err_t esp_wifi_scan_stop() {
    assert(scanning);
    scanning = false;
    ++scansCancelled;
    return ESP_OK;
}

esp_err_t esp_wifi_scan_get_ap_num(uint16_t* count) {
    assert(radio && !scanning);
    *count = available;
    return ESP_OK;
}

esp_err_t esp_wifi_scan_get_ap_records(uint16_t* count, wifi_ap_record_t* data) {
    assert(*count <= available);
    for(uint16_t i = 0; i < *count; ++i) {
        data[i] = {};
        data[i].primary = 11;
        data[i].rssi = -60;
        data[i].authmode = i % 2 ? WIFI_AUTH_WPA3_PSK : WIFI_AUTH_OPEN;
        if(i % 3) data[i].ssid[0] = 'A';
    }
    return ESP_OK;
}

int main() {
    assert(wifi_scan::state() == WBLP_WIFI_IDLE);
    wifi_scan::start();
    wifi_scan::start();
    assert(scanStarts == 1 && wifi_scan::state() == WBLP_WIFI_RUNNING);
    wifi_scan::update();
    assert(scanning);
    wifi_event_sta_scan_done_t event{0};
    scanning = false;
    callback(nullptr, WIFI_EVENT, WIFI_EVENT_SCAN_DONE, &event);
    wifi_scan::update();
    assert(!radio && !driver && wifi_scan::state() == WBLP_WIFI_READY);
    assert(wifi_scan::count() == WBLP_WIFI_MAX);
    assert(wifi_scan::retained() == 300 && wifi_scan::detected() == 300 && allocations == 1);
    uint8_t record[WBLP_WIFI_RECORD_SIZE];
    assert(wifi_scan::record(WBLP_WIFI_MAX - 1, record));
    assert(wblp_wifi_valid_record(record, sizeof(record)));
    assert(record[WBLP_WIFI_AUTH] == WBLP_WIFI_AUTH_WPA3);
    assert(record[WBLP_WIFI_RSSI] == static_cast<uint8_t>(-60));
    assert(!wifi_scan::record(WBLP_WIFI_MAX, record));
    uint8_t full[WBLP_WIFI_FULL_RECORD_SIZE];
    assert(wifi_scan::full_record(267, full));
    assert(wblp_wifi_valid_full_record(full, sizeof(full)) && wblp_wifi_full_index(full) == 267);
    assert(full[WBLP_WIFI_AUTH] == WBLP_WIFI_AUTH_WPA3 && full[WBLP_WIFI_SSID_LENGTH] == 0);
    assert(wifi_scan::full_record(268, full) && full[WBLP_WIFI_AUTH] == WBLP_WIFI_AUTH_OPEN);
    assert(!wifi_scan::full_record(300, full));

    wifi_scan::start();
    assert(wifi_scan::count() == 0 && !allocations);
    wifi_scan::stop();
    assert(!radio && !driver && scansCancelled == 1 && wifi_scan::state() == WBLP_WIFI_IDLE);
    wifi_scan::start();
    now += 9000;
    wifi_scan::update();
    assert(!radio && !driver && scansCancelled == 2 && wifi_scan::state() == WBLP_WIFI_FAILED);

    psramBytes = 0;
    internalBytes = 32 * 1024 + 36 * sizeof(wifi_ap_record_t);
    wifi_scan::start();
    scanning = false;
    callback(nullptr, WIFI_EVENT, WIFI_EVENT_SCAN_DONE, &event);
    wifi_scan::update();
    assert(wifi_scan::retained() == 36 && wifi_scan::detected() == 300 && allocations == 1);
    assert(!wifi_scan::full_record(36, full));
    wifi_scan::stop();
    assert(!allocations && !wifi_scan::detected());

    internalBytes = 0;
    wifi_scan::start();
    scanning = false;
    callback(nullptr, WIFI_EVENT, WIFI_EVENT_SCAN_DONE, &event);
    wifi_scan::update();
    assert(wifi_scan::state() == WBLP_WIFI_READY && !wifi_scan::retained());
    assert(wifi_scan::detected() == 300 && clearCalls == 1);
}
