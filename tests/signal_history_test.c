#include "history.h"
#include <assert.h>

int main(void) {
    SignalHistory history = {0};
    assert(!signal_history_stats(&history).valid);
    signal_history_push(&history, 1000, SignalMissing);
    assert(history.peak == SignalMissing);
    signal_history_push(&history, 3000, -60);
    signal_history_push(&history, 5000, -40);
    signal_history_push(&history, 7000, -80);
    SignalStats stats = signal_history_stats(&history);
    assert(stats.valid == 3 && stats.minimum == -80 && stats.maximum == -40 && stats.average == -60);
    assert(history.peak == -40);
    assert(signal_history_at(&history, 0).rssi == SignalMissing);
    assert(signal_history_at(&history, 3).elapsed_ms == 7000);

    for(uint32_t i = 0; i < SignalHistoryCapacity; ++i)
        signal_history_push(&history, 8000 + i * 1000, SignalMissing);
    assert(history.count == SignalHistoryCapacity);
    assert(signal_history_at(&history, 0).elapsed_ms == 8000);
    assert(signal_history_at(&history, SignalHistoryCapacity - 1).elapsed_ms == 67000);
    stats = signal_history_stats(&history);
    assert(!stats.valid && stats.minimum == SignalMissing && history.peak == -40);
    signal_history_push(&history, 68000, -50);
    assert(signal_history_stats(&history).average == -50 && history.peak == -40);
    signal_history_push(&history, 69000, -25);
    assert(history.peak == -25 && signal_history_at(&history, 0).elapsed_ms == 10000);
}
