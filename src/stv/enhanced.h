#pragma once
#include <array>
#include <cstdint>

namespace enhanced {
inline bool unified_arcade{};
inline bool active{}, single_step{}, cap_bonus{}, extend_stock{};
inline bool saturn_music{}, saturn_bullets{}, saturn_bullet_art_available{};
inline bool quick_boot{};
inline std::array<uint32_t, 2> reserve{};
inline constexpr uint32_t stock_address = 0x060bda2a;

inline uint8_t scoring_mask() {
    return (single_step ? 1 : 0) | (cap_bonus ? 2 : 0) | (extend_stock ? 4 : 0);
}

inline unsigned bonus_index(unsigned value) {
    return cap_bonus && value > 5 ? 5 : value;
}

}
