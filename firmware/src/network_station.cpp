#include "network_station.h"
#include "wifi_runtime.h"
#include <Arduino.h>
#include <esp_wifi.h>
#include <esp_wifi_default.h>
#include <esp_netif_defaults.h>

namespace {
esp_netif_t* station = nullptr;
bool driver = false, radio = false;
uint8_t state = WBLP_NET_IDLE;
uint32_t started = 0, nextPoll = 0;

bool releaseStation() {
    if(radio) {
        esp_wifi_disconnect();
        if(esp_wifi_stop() == ESP_OK) radio = false;
    }
    if(driver && !radio && esp_wifi_deinit() == ESP_OK) driver = false;
    if(!driver && station) {
        esp_netif_destroy_default_wifi(station);
        station = nullptr;
    }
    return !driver && !radio && !station;
}

uint8_t fail(uint8_t reason) {
    releaseStation();
    state = reason;
    return state;
}

void writeAddress(uint8_t* out, const esp_ip4_addr_t& address) {
    out[0] = esp_ip4_addr1(&address);
    out[1] = esp_ip4_addr2(&address);
    out[2] = esp_ip4_addr3(&address);
    out[3] = esp_ip4_addr4(&address);
}
}

namespace network_station {
uint8_t connect(const uint8_t* request) {
    if(!releaseStation()) return WBLP_NET_RADIO_BUSY;
    if(!wifi_runtime_ready()) return fail(WBLP_NET_FAILED);
    const esp_netif_config_t netifConfig = ESP_NETIF_DEFAULT_WIFI_STA();
    station = esp_netif_new(&netifConfig);
    if(!station) return fail(WBLP_NET_FAILED);
    if(esp_netif_attach_wifi_station(station) != ESP_OK ||
       esp_wifi_set_default_wifi_sta_handlers() != ESP_OK) return fail(WBLP_NET_FAILED);
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;
    if(esp_wifi_init(&init) != ESP_OK) return fail(WBLP_NET_FAILED);
    driver = true;
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
       esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) return fail(WBLP_NET_FAILED);

    wifi_config_t config{};
    const uint8_t ssidLen = request[WBLP_NET_SSID_LEN], passLen = request[WBLP_NET_PASSWORD_LEN];
    memcpy(config.sta.ssid, request + WBLP_NET_CONNECT_HEADER, ssidLen);
    memcpy(config.sta.password, request + WBLP_NET_CONNECT_HEADER + ssidLen, passLen);
    memcpy(config.sta.bssid, request, sizeof(config.sta.bssid));
    config.sta.bssid_set = true;
    config.sta.pmf_cfg.capable = true;
    const uint8_t auth = request[6];
    config.sta.pmf_cfg.required = auth == WBLP_WIFI_AUTH_WPA3;
    config.sta.threshold.authmode = auth == WBLP_WIFI_AUTH_OPEN ? WIFI_AUTH_OPEN :
        auth == WBLP_WIFI_AUTH_WPA3 ? WIFI_AUTH_WPA3_PSK : WIFI_AUTH_WPA2_PSK;
    const auto result = esp_wifi_set_config(WIFI_IF_STA, &config);
    wblp_clear_secret(&config, sizeof(config));
    if(result != ESP_OK || esp_wifi_start() != ESP_OK) return fail(WBLP_NET_FAILED);
    radio = true;
    if(esp_wifi_connect() != ESP_OK) return fail(WBLP_NET_FAILED);
    started = millis();
    nextPoll = started;
    state = WBLP_NET_CONNECTING;
    return state;
}

void stop() {
    state = releaseStation() ? WBLP_NET_IDLE : WBLP_NET_RADIO_BUSY;
}

bool inactive() { return !driver && !radio && !station; }
bool connected() { return state == WBLP_NET_CONNECTED; }

void update() {
    if(state != WBLP_NET_CONNECTING && state != WBLP_NET_CONNECTED) return;
    const uint32_t now = millis();
    if((int32_t)(now - nextPoll) < 0) return;
    nextPoll = now + 200;
    wifi_ap_record_t ap{};
    esp_netif_ip_info_t ip{};
    const bool online = esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
                        esp_netif_get_ip_info(station, &ip) == ESP_OK && ip.ip.addr;
    if(online) state = WBLP_NET_CONNECTED;
    else if(state == WBLP_NET_CONNECTED) fail(WBLP_NET_LINK_LOST);
    else if(now - started >= 20000) fail(WBLP_NET_FAILED);
}

bool local_network(uint8_t* address, uint8_t* mask) {
    esp_netif_ip_info_t ip{};
    if(state != WBLP_NET_CONNECTED || esp_netif_get_ip_info(station, &ip) != ESP_OK ||
       !ip.ip.addr || !ip.netmask.addr) return false;
    writeAddress(address, ip.ip);
    writeAddress(mask, ip.netmask);
    return true;
}

bool gateway_target(uint8_t* out) {
    esp_netif_ip_info_t ip{};
    if(state != WBLP_NET_CONNECTED || esp_netif_get_ip_info(station, &ip) != ESP_OK ||
       !ip.ip.addr || !ip.gw.addr || !ip.netmask.addr) return false;
    const uint32_t network = ip.ip.addr & ip.netmask.addr;
    const uint32_t broadcast = network | ~ip.netmask.addr;
    if((ip.gw.addr & ip.netmask.addr) != network || ip.gw.addr == network ||
       ip.gw.addr == broadcast || ip.gw.addr == ip.ip.addr) return false;
    writeAddress(out, ip.gw);
    return true;
}

void snapshot(uint8_t (&out)[WBLP_NET_STATE_LEN]) {
    memset(out, 0, sizeof(out));
    out[0] = state;
    if(state != WBLP_NET_CONNECTED) return;
    esp_netif_ip_info_t ip{};
    if(esp_netif_get_ip_info(station, &ip) != ESP_OK || !ip.ip.addr) {
        out[0] = fail(WBLP_NET_LINK_LOST);
        return;
    }
    writeAddress(out + WBLP_NET_IP_OFFSET, ip.ip);
    writeAddress(out + WBLP_NET_GATEWAY_OFFSET, ip.gw);
    esp_netif_dns_info_t dns{};
    if(esp_netif_get_dns_info(station, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK &&
       dns.ip.type == ESP_IPADDR_TYPE_V4) {
        writeAddress(out + WBLP_NET_DNS_OFFSET, dns.ip.u_addr.ip4);
    }
}
}
