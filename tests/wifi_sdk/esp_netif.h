#pragma once
#include "esp_event.h"
esp_err_t esp_netif_init();

struct esp_netif_t {};
struct esp_netif_config_t {};
struct esp_ip4_addr_t { uint32_t addr; };
struct esp_netif_ip_info_t { esp_ip4_addr_t ip, netmask, gw; };
struct esp_netif_dns_info_t {
    struct {
        struct { esp_ip4_addr_t ip4; } u_addr;
        uint8_t type;
    } ip;
};
constexpr int ESP_NETIF_DNS_MAIN = 0;
constexpr int ESP_IPADDR_TYPE_V4 = 0;
inline uint8_t esp_ip4_addr1(const esp_ip4_addr_t* address) { return address->addr & 255u; }
inline uint8_t esp_ip4_addr2(const esp_ip4_addr_t* address) { return (address->addr >> 8) & 255u; }
inline uint8_t esp_ip4_addr3(const esp_ip4_addr_t* address) { return (address->addr >> 16) & 255u; }
inline uint8_t esp_ip4_addr4(const esp_ip4_addr_t* address) { return (address->addr >> 24) & 255u; }
esp_netif_t* esp_netif_new(const esp_netif_config_t*);
esp_err_t esp_netif_get_ip_info(esp_netif_t*, esp_netif_ip_info_t*);
esp_err_t esp_netif_get_dns_info(esp_netif_t*, int, esp_netif_dns_info_t*);
