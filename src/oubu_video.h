// Indexed pilot-screen artwork and in-flight animation. Keep the game's
// sprite geometry, priority, fades, ticker, input prompts and credit counter.
#pragma once
#include "oubu_assets.h"
#include <algorithm>

namespace roster {
constexpr uint32_t select_texture = 0x100000, flight_texture = 0x200000;
constexpr uint16_t select_ink = 0x7a00, flight_ink = 0x7900;

inline unsigned little_colour(size_t bank, unsigned index) {
    auto p = card.data() + bank + 2 * index;
    return p[0] | (unsigned(p[1]) << 8);
}

inline void sprite(uint32_t& address, uint16_t& colour, uint16_t control, int w, int h,
                   const uint8_t* vram) {
    if (!any() || !available) return;
    if (w == 160 && h == 120 && colour == 0x400 && selecting() && pilot(bool(control & 0x10))) {
        address = select_texture;
        colour = select_ink;
        return;
    }
    if (w != 40 || h != 40 || address > 0x80000 - 1600 ||
        (colour != 0x40 && colour != 0x80) || !pilot(colour == 0x80)) return;
    // Sega streams only the current 40x40 animation cell to VDP1. Match it
    // against the retail blue ship so other 40x40 objects keep their own art.
    static constexpr uint32_t blue_frames[] = {
        0x64989d8b, 0xd7422704, 0x9479c520, 0x4f200520, 0x186ea164, 0x9bd749e2, 0x95cd80ce, 0xfc368756,
        0xb20243ce, 0x2796cad9, 0x1bbc66c7, 0x6ed49fde, 0x54568aa4, 0xdd8a38bd, 0xe39d3dc6, 0x26e8b93e,
        0xec2c7fbd, 0x95db304b, 0xde06a0b9, 0xfdac17e1, 0x55c1c534, 0xe69fe6f8, 0x77286ab7, 0x325b2240,
        0xf7a95e3d, 0x9176b4f8, 0xec8b9e32, 0x79c3798f, 0xbb9483fb, 0xdf4101cb, 0x3a0b79d7, 0x6b289ef0,
        0x19ac7c5f, 0x45b001da, 0xfdb2d3fb, 0x498a204f, 0x638bfcd0, 0x48e67761, 0x82429e97, 0x4b67f2ad,
        0x6599ef47, 0x3e50328f, 0xa0b9ff67, 0x863eb123, 0xf1b9ccc7, 0x371bfbac, 0x37f35dea, 0xb9a6e9bb,
        0xb41e4679, 0xba98d788, 0x47657491, 0xf2878e2d, 0x3a1e95fe, 0x81c5d6c5, 0x2c892702, 0xd67157f4,
        0x39445bce, 0xf74cdb0e, 0x160eda0a, 0xef2e15b9, 0x752b2155, 0xbb12ec93, 0x8d98f14c, 0xb8851183,
        0x9e996b2a, 0xbb721e72, 0x42d25112, 0xb8e8f895, 0xdc5e7dd9, 0xbb277db4, 0x73dbac4a, 0xa989dea7,
        0xce207413, 0x5ace7803, 0xd5328e27, 0x225537e9, 0x56a643d1, 0x79bc9344, 0x4d256b45, 0x1b767c99,
    };
    const uint32_t hash = sh2_crc32(vram + address, 1600);
    const auto* match = std::find(std::begin(blue_frames), std::end(blue_frames), hash);
    if (match != std::end(blue_frames)) {
        address = flight_texture + uint32_t(match - blue_frames) * 1600;
        colour = flight_ink;
    }
}

inline uint8_t sample(uint32_t address, unsigned index) {
    if (address >= flight_texture)
        return frames[address - flight_texture + index];
    // The native selector stretches and rotates its blue 160x120 cell. Fit
    // the donor's wide 168x92 silhouette into that cell without distorting it.
    const unsigned x = (index % 160) * 168 / 160;
    const unsigned y = index / 160;
    return y < 16 || y >= 104 ? 0 : card[ship_image + (y - 16) * 92 / 88 * 168 + x];
}

inline uint16_t sprite_colour(uint16_t ink) {
    if (trail_pixel(ink)) {
        const auto& palette = legacy ? legacy_web_data : web_data;
        const unsigned offset = 144 + 2 * (ink - trail_ink);
        return uint16_t(palette[offset] << 8 | palette[offset + 1]);
    }
    if ((ink & 0xff00) == select_ink) return uint16_t(little_colour(ship_palette, ink & 255));
    const auto* p = frames.data() + 128000 + ((ink & 15) - 1) * 2;
    return uint16_t(p[0] << 8 | p[1]);
}

// A negative result retains the Sega layer. Zero is transparent, and bit 15
// marks an opaque RGB555 dot. The other layers still compose over this one.
inline int panel(int layer, int x, int y) {
    if (x < 0 || x >= 352 || y < 0 || y >= 224) return -1;
    if (layer == 1 && !dual()) {
        const bool lower = y >= 128;
        if ((!lower && y >= 96) || !pilot(lower ? 0 : 1)) return -1;
        const unsigned px = x * 320 / 352, py = (lower ? y - 128 : y) * 88 / 96;
        if (english && px < 218) {
            const unsigned gray = card[english_profile + py * 218 + px] >> 3;
            return 0x8000 | gray * 0x421;
        }
        return 0x8000 | little_colour(profile_palette, card[profile_image + py * 320 + px]);
    }
    if (layer == 3) {
        const bool lower = y >= 128;
        if (!pilot(lower ? 1 : 0)) return -1;
        const int tx = x - (lower ? 16 : 200), ty = y - (lower ? 128 : 64);
        if (tx < 0 || tx >= 152 || ty < 0 || ty >= 32) return -1;
        const unsigned index = ty * 144 + tx * 144 / 152;
        if (english) {
            const auto value = card[english_name + index];
            if (value > 215) return 0;
            return 0x8000 | ((31 - value / 8) * 0x421);
        }
        const unsigned colour = card[name_image + index];
        return colour ? (0x8000 | little_colour(name_palette, colour)) : 0;
    }
    return -1;
}
}
