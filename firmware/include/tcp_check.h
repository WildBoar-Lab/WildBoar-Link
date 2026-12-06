#pragma once
#include "wblp_diagnostics.h"

namespace tcp_check {
// One active connection attempt. The caller owns the deadline and calls cancel on expiry.
uint8_t start(const uint8_t* address, uint16_t port, bool retain = false);
int take();
uint8_t poll();
bool active();
void cancel();
}
