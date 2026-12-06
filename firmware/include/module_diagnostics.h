#pragma once

#include "wblp_hardware.h"

namespace module_diagnostics {

struct Counters {
    uint32_t rxBytes;
    uint32_t txBytes;
    uint32_t rxFrames;
    uint32_t expiredSessions;
    uint32_t hello;
};

uint32_t uptime_seconds();
void identify_init();
void identify_start();
void identify_stop();
void identify_update();
void status(uint8_t (&out)[WBLP_HW_STATUS_LEN], const Counters& counters, uint32_t crcErrors,
            uint8_t activity);
void test(uint8_t (&out)[WBLP_HW_TEST_LEN]);

}
