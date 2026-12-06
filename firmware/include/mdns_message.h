#pragma once
#include "wblp_mdns.h"

namespace mdns_message {
enum { QueryMax = 48 };
struct Entry {
    uint8_t data[WBLP_MDNS_RECORD_SIZE];
    uint8_t identity[64];  // Length-prefixed DNS instance label, before display sanitization.
};
size_t query(uint8_t (&out)[QueryMax], uint16_t id, uint8_t service);
void collect(const uint8_t* data, size_t size, uint16_t id, uint8_t service,
             Entry (&records)[WBLP_MDNS_MAX], uint8_t& count);
}
