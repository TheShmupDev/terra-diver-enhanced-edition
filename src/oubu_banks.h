// Additional target and reticle storage for the optional PlayStation ship.
// Sega code can pass these guest addresses through registers and entity records.
#pragma once
#include "oubu_assets.h"
#include <array>
#include <cstdint>

namespace oubu {
#ifdef TERRA_STV
constexpr uint32_t records = 0x060c10ac, capacity = 0x06063ff4;
#else
constexpr uint32_t records = 0x060c8c30, capacity = 0x0606d104;
#endif
constexpr uint32_t targets = 0x41000000, markers = 0x41000200;
inline std::array<uint8_t, 208> extra{};
constexpr uint32_t web_base = 0x41001000;
using roster::legacy_web_data;

// Each virtual bank reserves sixteen slots. The original eight remain backed
// by game RAM so stage initialization and debugger reads see the same bytes.
inline uint8_t* byte(uint32_t address) {
    if (address - web_base < legacy_web_data.size()) return &legacy_web_data[address - web_base];
    const bool marker = address >= markers;
    const unsigned size = marker ? 96 : 8;
    const unsigned offset = address - (marker ? markers : targets);
    const unsigned player = offset / (16 * size);
    const unsigned within = offset % (16 * size);
    if (player >= 2 || within >= 9 * size) return nullptr;
    if (within < 8 * size) {
        const unsigned physical = (records & 0xfffff) + (marker ? 128 : 0);
        return &g_wram_h[physical + player * 8 * size + within];
    }
    auto* ninth = extra.data() + (marker ? 16 : 0);
    return ninth + player * size + within - 8 * size;
}

inline bool mapped(uint32_t a) {
    if (a - 0x41001200u < 16) return true;  // Converted HO-SEN colour indices.
    if (a - 0x41001100u < 8 && roster::any()) return true;
    return (a - targets < markers - targets + 2 * 16 * 96 || a - web_base < legacy_web_data.size()) && (roster::any() || ld16(capacity) == 9);
}

inline uint32_t read(uint32_t address, int width) {
    if (address - 0x41001200u < 16 && width == 2)
        return roster::trail_ink + (address - 0x41001200u) / 2;
    if (address == 0x41001100u) return 1;
    if (address == 0x41001104u) return 2;
    if (roster::available && address - web_base < legacy_web_data.size() && !roster::legacy) {
        uint32_t value = 0;
        for (int i = 0; i < width; ++i) value = (value << 8) | roster::web_data[(address - web_base + i) % legacy_web_data.size()];
        return value;
    }
    uint32_t value = 0;
    for (int i = 0; i < width; ++i) {
        auto* p = byte(address + i);
        value = (value << 8) | (p ? *p : 0);
    }
    return value;
}

inline void write(uint32_t address, uint32_t value, int width) {
    for (int i = width - 1; i >= 0; --i, value >>= 8)
        if (auto* p = byte(address + i)) *p = uint8_t(value);
}
}
