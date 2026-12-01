#pragma once
#include "oubu_roster.h"
#include <filesystem>
#include <fstream>
#include <vector>

namespace roster {
inline std::vector<uint8_t> frames, card;
inline std::array<uint8_t, 160> web_data{}, legacy_web_data{};
// Sega draws HO-SEN with indexed polygons. Keep its original priority and
// colour calculation, then resolve these eight indices from the PS1 palette.
inline constexpr uint16_t trail_ink = 0x78f0;
inline bool trail_pixel(uint16_t ink) {
    return (ink & 0xfff8) == trail_ink && (any() || legacy);
}
inline constexpr size_t ship_palette = 0, ship_image = 512, profile_palette = ship_image + 168*92,
                        profile_image = profile_palette + 512, name_image = profile_image + 320*88,
                        english_profile = name_image + 144*32, english_name = english_profile + 218*88,
                        name_palette = english_name + 144*32;

inline bool asset(const std::filesystem::path& path, size_t size, uint32_t crc, uint8_t* data) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() != std::streamoff(size)) return false;
    in.seekg(0);
    return in.read(reinterpret_cast<char*>(data), size) && sh2_crc32(data, size) == crc;
}
inline bool load(const std::filesystem::path& dir) {
    std::vector<uint8_t> ship(128030), selection(name_palette + 32);
    if (!asset(dir / "oubu.bin", ship.size(), 0x734b324c, ship.data()) ||
        !asset(dir / "oubu-web.bin", web_data.size(), 0x6fb40c0c, web_data.data()) ||
        !asset(dir / "oubu-select.bin", selection.size(), 0x430ff2fb, selection.data())) return false;
    frames.swap(ship);
    card.swap(selection);
    return available = true;
}
}
