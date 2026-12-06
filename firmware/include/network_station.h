#pragma once
#include "wblp_network.h"

namespace network_station {
uint8_t connect(const uint8_t* request);
void stop();
bool inactive();
void update();
bool connected();
bool local_network(uint8_t* address, uint8_t* mask);
bool gateway_target(uint8_t* out);
void snapshot(uint8_t (&out)[WBLP_NET_STATE_LEN]);
}
