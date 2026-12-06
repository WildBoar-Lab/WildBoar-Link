#pragma once
#include <esp_event.h>
#include <esp_netif.h>

inline bool wifi_runtime_ready() {
    static bool netifReady = false;
    if(!netifReady) {
        if(esp_netif_init() != ESP_OK) return false;
        netifReady = true;
    }
    const auto loop = esp_event_loop_create_default();
    return loop == ESP_OK || loop == ESP_ERR_INVALID_STATE;
}
