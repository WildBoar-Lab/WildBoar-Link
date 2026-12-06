#pragma once
#include <cstddef>
#include <cstdint>

uint32_t millis();
void delay(unsigned);
constexpr int SERIAL_8N1 = 0;

class HardwareSerial {
public:
    explicit HardwareSerial(int) {}
    void setRxBufferSize(size_t) {}
    void begin(unsigned, int, int, int) {}
    int available();
    int read();
    size_t write(const uint8_t*, size_t);
};

struct EspStub {
    uint32_t getFlashChipSize() { return 8 * 1024 * 1024; }
    uint32_t getPsramSize() { return 8 * 1024 * 1024; }
    uint32_t getFreeHeap() { return 180 * 1024; }
    uint32_t getMinFreeHeap() { return 128 * 1024; }
    uint32_t getFreePsram() { return 7 * 1024 * 1024; }
};

extern EspStub ESP;
