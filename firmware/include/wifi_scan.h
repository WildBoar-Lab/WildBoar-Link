#pragma once
#include <stdint.h>
#include "wblp_wifi.h"

namespace wifi_scan {
void start();
void stop();
bool inactive();
void update();
uint8_t state();
uint8_t count();
uint16_t retained();
uint16_t detected();
bool record(uint8_t index, uint8_t (&out)[WBLP_WIFI_RECORD_SIZE]);
bool full_record(uint16_t index, uint8_t (&out)[WBLP_WIFI_FULL_RECORD_SIZE]);
}
