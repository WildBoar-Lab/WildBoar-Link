#pragma once
#include "wblp_diagnostics.h"

namespace dns_message {
size_t query(uint8_t* out, uint16_t id, const uint8_t* name, size_t length);
enum class Response { Ignore, Address, NoAddress, Failed };
Response response(const uint8_t* message, size_t length, uint16_t id,
                  const uint8_t* name, size_t name_length, uint8_t* address);
}
