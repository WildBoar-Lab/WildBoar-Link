#pragma once
#include "wblp_diagnostics.h"
#include <sys/types.h>

namespace tls_transport {
constexpr ssize_t Retry = -2;
uint8_t start(const uint8_t* address, uint16_t port, const char* name, uint32_t epoch);
uint8_t poll();
ssize_t write(const void* data, size_t size);
ssize_t read(void* data, size_t size);
void close();
}
