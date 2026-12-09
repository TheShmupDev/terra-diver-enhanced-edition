#pragma once
#include <cstdint>

namespace terra_extend {

struct Layout {
    uint32_t scene, tick, pilots, threshold;
};

inline constexpr Layout arcade{0x0608da80, 0x060bd9a8, 0x060bd9c0, 0x060bda44};
inline constexpr Layout saturn{0x0608ffb8, 0x060c552c, 0x060c5540, 0x060c55c8};

template <class Read16, class Read32>
uint32_t observe(bool arcade_mode, Read16 read16, Read32 read32) {
    const auto& game = arcade_mode ? arcade : saturn;
    const auto scene = read16(game.scene);
    if (scene != 0x0602 && (arcade_mode || scene != 0x0702)) return 0;
    if (!read32(game.tick)) return 0;
    const auto pilots = read16(game.pilots);
    // Only use the proven P1 slot; don't mislabel a co-op or P2-only
    // target, and disappear during P1's continue prompt.
    if (!(pilots >> 8) || (pilots & 0xff)) return 0;

    // The original award routine advances this guest field when it grants
    // a life. It already reflects the active game's extend rules (including
    // Saturn's configurable thresholds). Zero means there is no next award.
    return read32(game.threshold);
}

}
