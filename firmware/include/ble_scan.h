#pragma once
#include "wblp_ble.h"

namespace ble_scan {
void start();
void stop();
bool inactive();
void update();
uint8_t state();
uint8_t count();
bool record(uint8_t index, uint8_t (&out)[WBLP_BLE_RECORD_SIZE]);
}

namespace ble_gatt {
void start(uint8_t index);
void stop();
void update();
void snapshot(uint8_t (&out)[WBLP_BLE_GATT_STATE_SIZE]);
bool record(uint8_t index, uint8_t (&out)[WBLP_BLE_GATT_RECORD_SIZE]);
void characteristic_state(uint8_t service, uint8_t (&out)[WBLP_BLE_CHAR_STATE_SIZE]);
bool characteristic_record(
    uint8_t service, uint8_t index, uint8_t (&out)[WBLP_BLE_CHAR_RECORD_SIZE]);
void read_start(uint8_t service, uint8_t index);
void read_stop();
uint8_t read_snapshot(uint8_t (&out)[WBLP_BLE_READ_RESULT_MAX]);
}
