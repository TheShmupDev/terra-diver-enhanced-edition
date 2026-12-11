#pragma once
#include <string_view>

namespace terra_audio {
inline constexpr char buffer_key[] = "buffering";
inline constexpr char buffer_label[] = "Sound buffering";
inline constexpr char buffer_help[] =
    "Increase buffering if sound crackles or cuts out. Higher buffering may slightly delay sound effects.";
inline constexpr const char* buffer_names[] = {"Normal", "High"};
inline constexpr const char* buffer_names_ja[] = {"標準", "高"};

struct Buffer {
    const char* value;
    int startup_ms, refill_below_ms, refill_to_ms;
    // D3D11 observes actual queue depth instead of predicting the next frame wait.
    int observed_refill_frames;
    constexpr int frames() const { return (44100 * startup_ms + 999) / 1000; }
    constexpr int refill_frames() const { return 44100 * refill_to_ms / 1000; }
};
// Normal retains the original thresholds. High starts rebuilding the reserve
// before a second short stall can drain it. Only use existing idle time.
inline constexpr Buffer buffers[] = {
    {"normal", 50, 6, 25, 0},
    {"high", 100, 35, 75, 44100 * 35 / 1000},
};
inline constexpr int buffer_index(std::string_view value) {
    return value == "high" ? 1 : 0;
}
}
