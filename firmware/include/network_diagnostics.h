#pragma once
#include "wblp_diagnostics.h"
#include "wblp_range.h"

namespace network_diagnostics {
void gateway(const uint8_t* address);
void lookup(const uint8_t* server, const uint8_t* name, size_t size);
void tcp(const uint8_t* endpoint, size_t size);
void head(const uint8_t* endpoint, size_t size, bool secure, bool get = false, bool preview = false, bool post = false);
void range_start(uint8_t block);
void range_stop();
void range_snapshot(uint8_t (&out)[WBLP_RANGE_SIZE]);
void cancel();
void update();
size_t take_preview(uint8_t* out);
bool content_length(uint32_t& length);
size_t snapshot(uint8_t (&out)[WBLP_DIAG_HTTP_RESULT_LEN]);
}
