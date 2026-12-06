#include "network_station.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include <cassert>

namespace {
uint32_t now;
bool associated, hasIp, driver, radio, netifAllocated;
unsigned initializationCount;
esp_netif_t iface;
}

uint32_t millis() { return now; }
esp_err_t esp_netif_init() {
    assert(++initializationCount == 1);
    return ESP_OK;
}
esp_err_t esp_event_loop_create_default() { return ESP_OK; }
esp_netif_t* esp_netif_new(const esp_netif_config_t*) {
    assert(!netifAllocated);
    netifAllocated = true;
    return &iface;
}
esp_err_t esp_netif_attach_wifi_station(esp_netif_t* handle) {
    assert(handle == &iface && netifAllocated);
    return ESP_OK;
}
esp_err_t esp_wifi_set_default_wifi_sta_handlers() { return ESP_OK; }
void esp_netif_destroy_default_wifi(esp_netif_t* handle) {
    assert(handle == &iface && netifAllocated && !driver);
    netifAllocated = false;
}
esp_err_t esp_wifi_init(const wifi_init_config_t* config) {
    assert(!config->nvs_enable && !driver);
    driver = true;
    return ESP_OK;
}
esp_err_t esp_wifi_set_storage(int storage) {
    assert(driver && storage == WIFI_STORAGE_RAM);
    return ESP_OK;
}
esp_err_t esp_wifi_set_mode(int mode) {
    assert(driver && mode == WIFI_MODE_STA);
    return ESP_OK;
}
esp_err_t esp_wifi_set_config(int interface, const wifi_config_t* config) {
    assert(interface == WIFI_IF_STA && driver);
    assert(config->sta.bssid_set && config->sta.bssid[0] == 0x12);
    assert(!memcmp(config->sta.ssid, "Lab", 4));
    assert(!memcmp(config->sta.password, "testpass", 9));
    assert(config->sta.threshold.authmode == WIFI_AUTH_WPA3_PSK);
    assert(config->sta.pmf_cfg.capable && config->sta.pmf_cfg.required);
    return ESP_OK;
}
esp_err_t esp_wifi_start() {
    assert(driver && !radio);
    radio = true;
    return ESP_OK;
}
esp_err_t esp_wifi_connect() {
    assert(radio);
    return ESP_OK;
}
esp_err_t esp_wifi_disconnect() {
    assert(radio);
    associated = false;
    hasIp = false;
    return ESP_OK;
}
esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t*) {
    return associated ? ESP_OK : ESP_ERR_INVALID_STATE;
}
esp_err_t esp_netif_get_ip_info(esp_netif_t*, esp_netif_ip_info_t* info) {
    info->ip.addr = hasIp ? 0x1401a8c0u : 0;
    info->gw.addr = 0x0101a8c0u;
    info->netmask.addr = 0x00ffffffu;
    return ESP_OK;
}
esp_err_t esp_netif_get_dns_info(esp_netif_t*, int kind, esp_netif_dns_info_t* info) {
    assert(kind == ESP_NETIF_DNS_MAIN);
    info->ip.type = ESP_IPADDR_TYPE_V4;
    info->ip.u_addr.ip4.addr = 0x0101a8c0u;
    return ESP_OK;
}
esp_err_t esp_wifi_stop() {
    assert(radio);
    radio = false;
    return ESP_OK;
}
esp_err_t esp_wifi_deinit() {
    assert(driver && !radio);
    driver = false;
    return ESP_OK;
}

int main() {
    const uint8_t request[] = {0x12, 2, 3, 4, 5, 6, WBLP_WIFI_AUTH_WPA3, 3, 8,
                               'L', 'a', 'b', 't', 'e', 's', 't', 'p', 'a', 's', 's'};
    static_assert(sizeof(request) == WBLP_NET_CONNECT_HEADER + 3 + 8, "fixture");
    assert(wblp_net_valid_connect(request, sizeof(request)));
    uint8_t state[WBLP_NET_STATE_LEN];
    assert(network_station::connect(request) == WBLP_NET_CONNECTING);
    associated = true;
    network_station::update();
    network_station::snapshot(state);
    assert(state[0] == WBLP_NET_CONNECTING);
    hasIp = true;
    now += 200;
    network_station::update();
    network_station::snapshot(state);
    assert(state[0] == WBLP_NET_CONNECTED && wblp_net_valid_state(state, sizeof(state)));
    assert(state[WBLP_NET_IP_OFFSET] == 192 && state[WBLP_NET_IP_OFFSET + 3] == 20);
    assert(state[WBLP_NET_GATEWAY_OFFSET + 3] == 1 && state[WBLP_NET_DNS_OFFSET + 3] == 1);
    uint8_t target[4];
    assert(network_station::gateway_target(target) && target[0] == 192 && target[3] == 1);
    associated = false;
    now += 200;
    network_station::update();
    network_station::snapshot(state);
    assert(state[0] == WBLP_NET_LINK_LOST && network_station::inactive());

    assert(network_station::connect(request) == WBLP_NET_CONNECTING);
    now += 20000;
    network_station::update();
    network_station::snapshot(state);
    assert(state[0] == WBLP_NET_FAILED && network_station::inactive());
    assert(network_station::connect(request) == WBLP_NET_CONNECTING);
    network_station::stop();
    network_station::snapshot(state);
    assert(state[0] == WBLP_NET_IDLE && network_station::inactive());
}
