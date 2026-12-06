#include "module_diagnostics.h"

#include <Arduino.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <cstdlib>
#include <esp32-hal-rgb-led.h>
#include "link_board.h"
#include "link_build.h"

namespace {
const char buildId[] = "WBL:freenove-n8r8:" LINK_BUILD_VERSION;
constexpr uint32_t IdentifyDurationMs = 2000;
uint32_t identifyStarted;
bool identifying;

uint8_t resetReason() {
    switch(esp_reset_reason()) {
    case ESP_RST_POWERON: return WBLP_HW_RESET_POWERON;
    case ESP_RST_EXT: return WBLP_HW_RESET_EXTERNAL;
    case ESP_RST_SW: return WBLP_HW_RESET_SOFTWARE;
    case ESP_RST_PANIC: return WBLP_HW_RESET_PANIC;
    case ESP_RST_INT_WDT: return WBLP_HW_RESET_INTERRUPT_WDT;
    case ESP_RST_TASK_WDT: return WBLP_HW_RESET_TASK_WDT;
    case ESP_RST_WDT: return WBLP_HW_RESET_OTHER_WDT;
    case ESP_RST_DEEPSLEEP: return WBLP_HW_RESET_SLEEP;
    case ESP_RST_BROWNOUT: return WBLP_HW_RESET_BROWNOUT;
    case ESP_RST_SDIO: return WBLP_HW_RESET_SDIO;
    default: return WBLP_HW_RESET_UNKNOWN;
    }
}

bool codecRoundtrip() {
    constexpr uint8_t payload[] = {0x00, 0x7e, 0x7d, 0xff};
    constexpr uint16_t sequence = 0xcafe;
    uint8_t encoded[WBLP_WIRE];
    const size_t size = wblp_encode(encoded, WBLP_HW_TEST_RESULT, sequence, payload, sizeof(payload));
    WblpDecoder scratch{};
    unsigned count = 0;
    for(size_t i = 0; i < size; ++i) {
        WblpFrame frame{};
        if(!wblp_feed(&scratch, encoded[i], &frame)) continue;
        if(frame.version != WBLP_VERSION || frame.type != WBLP_HW_TEST_RESULT ||
           frame.sequence != sequence || frame.size != sizeof(payload) ||
           memcmp(frame.payload, payload, sizeof(payload)) != 0) return false;
        ++count;
    }
    return count == 1;
}

bool ramProbe() {
    constexpr size_t size = 256;
    auto* allocation = static_cast<uint8_t*>(std::malloc(size));
    if(!allocation) return false;
    volatile uint8_t* probe = allocation;
    for(size_t i = 0; i < size; ++i) probe[i] = static_cast<uint8_t>(i ^ 0xa5);
    bool valid = true;
    for(size_t i = 0; i < size; ++i) {
        if(probe[i] != static_cast<uint8_t>(i ^ 0xa5)) {
            valid = false;
            break;
        }
    }
    std::free(allocation);
    return valid;
}
}

namespace module_diagnostics {

void identify_init() {
    if(LinkHasRgbLed) neopixelWrite(LinkRgbLed, 0, 0, 0);
}

void identify_start() {
    if(LinkHasRgbLed) {
        neopixelWrite(LinkRgbLed, 0, 0, 12);
        identifyStarted = millis();
        identifying = true;
    }
}

void identify_stop() {
    if(!identifying) return;
    if(LinkHasRgbLed) neopixelWrite(LinkRgbLed, 0, 0, 0);
    identifying = false;
}

void identify_update() {
    if(identifying && millis() - identifyStarted >= IdentifyDurationMs) identify_stop();
}

uint32_t uptime_seconds() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000000);
}

void status(uint8_t (&out)[WBLP_HW_STATUS_LEN], const Counters& counters, uint32_t crcErrors,
            uint8_t activity) {
    memset(out, 0, sizeof(out));
    wblp_put32(out + WBLP_HW_UPTIME, uptime_seconds());
    out[WBLP_HW_RESET] = resetReason();
    const char* version = buildId + sizeof("WBL:freenove-n8r8:") - 1;
    for(uint8_t part = 0; part < 3; ++part) {
        char* end = nullptr;
        out[WBLP_HW_VERSION + part] = static_cast<uint8_t>(std::strtoul(version, &end, 10));
        version = end + 1;
    }
    out[WBLP_HW_ACTIVE] = activity;
    wblp_put32(out + WBLP_HW_FREE_HEAP, ESP.getFreeHeap());
    wblp_put32(out + WBLP_HW_MIN_HEAP, ESP.getMinFreeHeap());
    wblp_put32(out + WBLP_HW_FREE_PSRAM, ESP.getFreePsram());
    wblp_put32(out + WBLP_HW_RX_BYTES, counters.rxBytes);
    wblp_put32(out + WBLP_HW_TX_BYTES, counters.txBytes);
    wblp_put32(out + WBLP_HW_RX_FRAMES, counters.rxFrames);
    wblp_put32(out + WBLP_HW_CRC_ERRORS, crcErrors);
    wblp_put32(out + WBLP_HW_EXPIRED_SESSIONS, counters.expiredSessions);
    wblp_put32(out + WBLP_HW_HELLO_COUNT, counters.hello);
}

void test(uint8_t (&out)[WBLP_HW_TEST_LEN]) {
    constexpr uint8_t reference[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    out[0] = WBLP_HW_TEST_CRC | WBLP_HW_TEST_CODEC | WBLP_HW_TEST_RAM;
    out[1] = 0;
    if(wblp_crc(reference, sizeof(reference)) == 0x29b1) out[1] |= WBLP_HW_TEST_CRC;
    if(codecRoundtrip()) out[1] |= WBLP_HW_TEST_CODEC;
    if(ramProbe()) out[1] |= WBLP_HW_TEST_RAM;
}

}
