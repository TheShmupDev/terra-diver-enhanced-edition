#pragma once
#include "../src/desktop/menu_tiles.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace setup::launcher_tiles {
// Read only the first four sectors of the HUD bank from the player's copy.
// Both editions put the printable alphabet and the 1P marker at the same tiles.
using Bytes = std::array<uint8_t, 8192>;
struct Bank {
    score_notice::HudFont font;
    menu_tiles::Ship ship;

    bool extract(const Bytes& bytes) {
        std::copy_n(bytes.begin() + ' '*32, font.size(), font.begin());
        std::copy_n(bytes.begin() + 0xc5*32, ship.size(), ship.begin());
        return SDL_crc32(0, font.data(), font.size()) == score_notice::font_crc &&
               SDL_crc32(0, ship.data(), ship.size()) == menu_tiles::ship_crc;
    }
};

inline bool disc(const std::filesystem::path& path, Bank& bank) {
    std::ifstream track(path, std::ios::binary);
    Bytes bytes;
    for (size_t offset = 0; offset < bytes.size(); offset += 2048) {
        track.seekg((0x524000 + offset) / 2048 * 2352 + 16); // MODE1/2352
        if (!track.read(reinterpret_cast<char*>(bytes.data() + offset), 2048)) return false;
    }
    return bank.extract(bytes);
}

inline bool cartridge(const std::filesystem::path& path, Bank& bank) {
    // ST-V's boot graphics stream at 0x2260050c uses literal runs and
    // overlapping copies from the preceding 256 bytes (SH-2 routine 0x06004790).
    std::ifstream rom(path, std::ios::binary);
    rom.seekg(0x60050c);
    Bytes bytes;
    for (size_t pos = 0; pos < bytes.size();) {
        const int token = rom.get();
        if (token <= 0) return false;
        const size_t count = std::min<size_t>(token == 0x80 ? 256 : token & 127, bytes.size() - pos);
        if (token & 128) {
            const int offset = rom.get();
            if (offset < 0 || size_t(offset) >= pos) return false;
            for (size_t i = 0; i < count; ++i, ++pos) bytes[pos] = bytes[pos - offset - 1];
        } else {
            if (!rom.read(reinterpret_cast<char*>(bytes.data() + pos), count)) return false;
            pos += count;
        }
    }
    return bank.extract(bytes);
}
}
