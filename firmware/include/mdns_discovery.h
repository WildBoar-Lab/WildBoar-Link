#pragma once
#include "wblp_mdns.h"

namespace mdns_discovery {
void start(uint8_t service);
void stop();
void update();
void snapshot(uint8_t (&out)[3]);
bool record(uint8_t index, uint8_t (&out)[WBLP_MDNS_RECORD_SIZE]);
}
