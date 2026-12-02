// Indexed pilot-screen artwork and in-flight animation. Keep the game's
// sprite geometry, priority, fades, ticker, input prompts and credit counter.
#pragma once
#include "oubu_assets.h"
#include <algorithm>

namespace roster {
constexpr uint32_t select_texture = 0x100000, flight_texture = 0x200000, launch_texture = 0x300000;
constexpr uint16_t select_ink = 0x7a00, flight_ink = 0x7900, launch_ink = 0x7b00;

// Both games enter the launch loader before the confirmed pilot card is blanked.
inline bool selector_display(bool pilot_planes = true) {
    return selecting() || (pilot_planes && ld16(scene()) == 0x0400);
}

inline unsigned little_colour(size_t bank, unsigned index) {
    auto p = card.data() + bank + 2 * index;
    return p[0] | (unsigned(p[1]) << 8);
}

struct LaunchCell {
    unsigned frame;
    std::array<unsigned, 8> light;
};
inline std::array<LaunchCell, 2> launch_cells;

// The lift streams a separate 64x64 hull for each pilot. Use its wing span
// to follow the bank out of the shaft and its lighting to shade the PS1 hull.
inline void prepare_launch_cell(unsigned player, const uint8_t* hull) {
    auto& cell = launch_cells[player];
    // Mean RGB555 luminance of each eight-row band under the shaft lights.
    constexpr unsigned lit[] = {40, 32, 70, 59, 65, 78, 82, 88};
    unsigned left = 64, right = 0;
    for (unsigned band = 0; band < cell.light.size(); ++band) {
        unsigned light = 0, count = 0;
        for (unsigned i = band * 512; i < (band + 1) * 512; ++i) {
            const unsigned index = hull[i];
            if (!index) continue;
            const auto* rgb = g_vdp2_cram + (0x100 + index) * 2;
            const unsigned c = (unsigned(rgb[0]) << 8) | rgb[1];
            light += 2 * (c & 31) + 4 * ((c >> 5) & 31) + ((c >> 10) & 31);
            ++count;
            left = std::min(left, i % 64);
            right = std::max(right, i % 64);
        }
        cell.light[band] = count ? std::clamp(15 * light / (lit[band] * count), 4u, 15u) : 15;
    }
    const int width = int(right) - int(left) + 1;
    cell.frame = std::clamp(54 - width, 0, 8);
}

inline void sprite(uint32_t& address, uint16_t& colour, uint16_t control, int w, int h,
                   const uint8_t* vram) {
    if (!any() || !available) return;
    if (w == 160 && h == 120 && colour == 0x400 && selector_display() && pilot(bool(control & 0x10))) {
        address = select_texture;
        colour = select_ink;
        return;
    }
    if (w == 64 && h == 64 && colour == 0x100 && ld8(scene()) == 4 &&
        (address == 0x37440 || address == 0x36440)) {
        const unsigned player = address == 0x36440;
        if (pilot(player)) {
            prepare_launch_cell(player, vram + address);
            address = launch_texture + player;
            colour = launch_ink;
        }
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
    if (address >= launch_texture) {
        const auto& cell = launch_cells[address - launch_texture];
        // The PS1 animation is centred in a padded 40x40 cell. Scale around
        // its centre so the original nozzle stays over the moving exhaust.
        const unsigned x = 4 + (index % 64) * 8 / 7, y = 4 + (index / 64) * 8 / 7;
        const auto* dot = frames.data() + cell.frame * 1600 + y / 2 * 40 + x / 2;
        // Scale2x keeps the PS1 palette and smooths the wing diagonals.
        unsigned ink = *dot;
        if (dot[-1] != dot[1] && dot[-40] != dot[40]) {
            const auto across = dot[(x & 1) ? 1 : -1];
            if (across == dot[(y & 1) ? 40 : -40]) ink = across;
        }
        return ink ? (cell.light[index / 512] << 4) | ink : 0;
    }
    if (address >= flight_texture)
        return frames[address - flight_texture + index];
    // The native selector stretches and rotates its blue 160x120 cell. Fit
    // the donor's wide 168x92 silhouette into that cell without distorting it.
    const unsigned x = (index % 160) * 168 / 160;
    const unsigned y = index / 160;
    if (y < 16 || y >= 104) return 0;
    const uint8_t ink = card[ship_image + (y - 16) * 92 / 88 * 168 + x];
    // The imported cutout uses index 255 for empty space. VDP1 uses zero.
    return ink == 255 ? 0 : ink;
}

inline uint16_t sprite_colour(uint16_t ink) {
    if (trail_pixel(ink)) {
        const auto& palette = legacy ? legacy_web_data : web_data;
        const unsigned offset = 144 + 2 * (ink - trail_ink);
        return uint16_t(palette[offset] << 8 | palette[offset + 1]);
    }
    if ((ink & 0xff00) == select_ink) return uint16_t(little_colour(ship_palette, ink & 255));
    const auto* p = frames.data() + 128000 + ((ink & 15) - 1) * 2;
    const uint16_t rgb = uint16_t(p[0] << 8 | p[1]);
    if ((ink & 0xff00) == launch_ink) {
        const unsigned brightness = (ink >> 4) & 15;
        const auto channel = [&](unsigned shift) { return (((rgb >> shift) & 31) * brightness + 7) / 15; };
        return uint16_t(0x8000 | channel(0) | channel(5) << 5 | channel(10) << 10);
    }
    return rgb;
}

// A negative result retains the Sega layer. Zero is transparent, and bit 15
// marks an opaque RGB555 dot. The other layers still compose over this one.
inline int panel(int layer, int x, int y, uint32_t plane) {
    if (x < 0 || x >= 352 || y < 0 || y >= 224) return -1;
    if (layer == 1 && !dual()) {
        const bool lower = y >= 128;
        if ((!lower && y >= 96) || !pilot(lower ? 0 : 1)) return -1;
        const unsigned px = x * 320 / 352, py = (lower ? y - 128 : y) * 88 / 96;
        if (terra_language::active == terra_language::Full && px < 218) {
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
        // Both selectors replace the native ship name with the confirmation
        // stamp on NBG3. The fourth tile of each name's top row identifies
        // the Japanese or English name while that player is still choosing.
        const unsigned cell = lower ? 16 * 64 + 5 : 8 * 64 + 28;
        const uint8_t* entry = g_vdp2_vram + ((plane + 2 * cell) & 0x7fffe);
        const unsigned name = (unsigned(entry[0]) << 8) | entry[1];
        if (name != 0x3c04 && name != 0x5c10) return -1;
        const unsigned index = ty * 144 + tx * 144 / 152;
        if (terra_language::active == terra_language::Full) {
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
