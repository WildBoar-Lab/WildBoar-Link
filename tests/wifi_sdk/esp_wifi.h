#pragma once
#include "esp_event.h"

enum wifi_auth_mode_t {
    WIFI_AUTH_OPEN,
    WIFI_AUTH_WEP,
    WIFI_AUTH_WPA_PSK,
    WIFI_AUTH_WPA2_PSK,
    WIFI_AUTH_WPA_WPA2_PSK,
    WIFI_AUTH_WPA2_ENTERPRISE,
    WIFI_AUTH_WPA3_PSK,
    WIFI_AUTH_WPA2_WPA3_PSK,
    WIFI_AUTH_WPA3_ENT_192
};
constexpr int WIFI_SCAN_TYPE_PASSIVE = 1;
constexpr int WIFI_STORAGE_RAM = 1;
constexpr int WIFI_MODE_STA = 1;

struct wifi_event_sta_scan_done_t { unsigned status; };
struct wifi_init_config_t { int nvs_enable; };
#define WIFI_INIT_CONFIG_DEFAULT() wifi_init_config_t{1}
struct wifi_scan_config_t {
    bool show_hidden;
    int scan_type;
    struct { unsigned passive; } scan_time;
};
struct wifi_ap_record_t {
    uint8_t bssid[6], ssid[33];
    int8_t rssi;
    uint8_t primary;
    wifi_auth_mode_t authmode;
};

esp_err_t esp_wifi_init(const wifi_init_config_t*);
esp_err_t esp_wifi_deinit();
esp_err_t esp_wifi_start();
esp_err_t esp_wifi_stop();
esp_err_t esp_wifi_set_storage(int);
esp_err_t esp_wifi_set_mode(int);
esp_err_t esp_wifi_scan_start(const wifi_scan_config_t*, bool);
esp_err_t esp_wifi_scan_stop();
esp_err_t esp_wifi_scan_get_ap_num(uint16_t*);
esp_err_t esp_wifi_scan_get_ap_records(uint16_t*, wifi_ap_record_t*);
esp_err_t esp_wifi_clear_ap_list();

constexpr int WIFI_IF_STA = 0;
struct wifi_config_t {
    struct {
        uint8_t ssid[32], password[64], bssid[6];
        bool bssid_set;
        struct { bool capable, required; } pmf_cfg;
        struct { wifi_auth_mode_t authmode; } threshold;
    } sta;
};
esp_err_t esp_wifi_set_config(int, const wifi_config_t*);
esp_err_t esp_wifi_connect();
esp_err_t esp_wifi_disconnect();
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t*);
