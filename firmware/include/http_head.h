#pragma once
#include "wblp_diagnostics.h"

namespace http_head {
uint8_t start(const uint8_t* request, size_t size, bool secure = false, uint32_t epoch = 0, bool get = false, bool preview = false, bool post = false);
uint8_t poll();
uint16_t status_code();
bool content_length(uint32_t& out);
size_t take_preview(uint8_t* out);
void clear_preview();
bool active();
void cancel();
}
