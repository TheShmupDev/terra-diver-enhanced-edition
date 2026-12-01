#pragma once
#include <array>
#include <cstdint>

namespace enhanced {
inline bool active{}, single_step{}, cap_bonus{}, extend_stock{};
inline bool saturn_music{}, saturn_bullets{};
inline bool quick_boot{};
inline std::array<uint32_t, 2> reserve{};
inline constexpr uint32_t stock_address = 0x060bda2a;

inline unsigned bonus_index(unsigned value) {
    return cap_bonus && value > 5 ? 5 : value;
}

}
