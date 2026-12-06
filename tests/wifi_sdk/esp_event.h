#pragma once
#include <cstdint>

using esp_err_t = int;
using esp_event_base_t = int;
using esp_event_handler_instance_t = void*;
using esp_event_handler_t = void (*)(void*, esp_event_base_t, int32_t, void*);
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_ERR_INVALID_STATE = -1;
constexpr esp_event_base_t WIFI_EVENT = 1;
constexpr int32_t WIFI_EVENT_SCAN_DONE = 2;

esp_err_t esp_event_loop_create_default();
esp_err_t esp_event_handler_instance_register(
    esp_event_base_t, int32_t, esp_event_handler_t, void*, esp_event_handler_instance_t*);
esp_err_t esp_event_handler_instance_unregister(
    esp_event_base_t, int32_t, esp_event_handler_instance_t);
