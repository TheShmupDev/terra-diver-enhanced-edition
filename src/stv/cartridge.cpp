#include "board.h"
#include "enhanced.h"
#include "../oubu_library.h"
#include "host.h"
#include "saturn.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;
uint8_t* terra_oubu_web_data();
namespace {
std::vector<uint8_t> cartridge, firmware;

bool read_verified_image(const fs::path& path, uint32_t expected_size, uint32_t expected_crc, std::vector<uint8_t>& data) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != std::streamoff(expected_size)) return false;
    data.resize(expected_size);
    file.seekg(0);
    return file.read(reinterpret_cast<char*>(data.data()), expected_size) && sh2_crc32(data.data(), expected_size) == expected_crc;
}

bool load_oubu_assets(const fs::path& folder, std::string& error) {
    const auto &ship_folder = roster::library.empty() ? folder : roster::library;
    std::vector<uint8_t> ship;
    constexpr size_t sprite_bytes = 80 * 40 * 40;
    if (!read_verified_image(ship_folder / "oubu.bin", sprite_bytes + 30, 0x734b324cu, ship)) {
        error = "The bundled Ōbu ship is missing or damaged.";
        return false;
    }
    std::vector<uint8_t> webs;
    if (!read_verified_image(ship_folder / "oubu-web.bin", 160, 0x6fb40c0cu, webs)) {
        error = "The bundled Ōbu weapon data is missing or damaged.";
        return false;
    }
    std::copy(webs.begin(), webs.end(), terra_oubu_web_data());
    // Both players share the 80 JUET blue-ship frames and have separate palette banks.
    std::copy_n(ship.begin(), sprite_bytes, cartridge.begin() + 0xc05dc8);
    for (auto offset : {0xc059ca, 0xc05bca})
        std::copy(ship.begin() + sprite_bytes, ship.end(), cartridge.begin() + offset);
    // The firmware copies the resident web tables from the odd-byte ROM aperture.
    auto write_program_byte = [&](uint32_t address, uint8_t byte) {
        const auto offset = 0x1000 + address - 0x06004000;
        cartridge[2 * offset + 1] = cartridge[0x200000 + offset] = cartridge[0x300000 + offset] = byte;
    };
    // SLPS-01172 gives Ōbu the third pilot's eight shot lists.
    // Both Sega programs have matching lists and 12-byte projectile records.
    for (unsigned i = 0; i < 32; ++i) {
        const auto source_offset = 0x1000 + 0x0606f490 - 0x06004000 + i;
        write_program_byte(0x0606f470 + i, cartridge[2 * source_offset + 1]);
    }
    write_program_byte(0x06062004, 0x04); // Ōbu movement, 4.5 pixels per tick (8.8)
    write_program_byte(0x06062005, 0x80);
    write_program_byte(0x06063fe7, 2); // second geometry, Ouka
    write_program_byte(0x06063ff5, 9); // PlayStation Ōbu lock capacity
    write_program_byte(0x06063ffd, 1); // Ōbu parameter in the PlayStation AC table
    return true;
}
} // namespace

std::filesystem::path enhanced_data_track;
#include "enhanced_media.inc"

bool stv_load_roms(const fs::path& cartridge_path, std::string& error) {
    auto folder = cartridge_path.parent_path();
    if (enhanced::active && enhanced_data_track.empty()) enhanced_data_track = imported_bullet_track(folder);
    if (!read_verified_image(cartridge_path, 0x1200000, 0x2b73a5dau, cartridge) ||
        !read_verified_image(folder / "firmware.bin", 0x80000, 0xd71bebaau, firmware)) {
        error = "Import sokyugrt.zip and stvbios.zip with port.py prepare-stv.";
        return false;
    }
    return !stv_oubu || load_oubu_assets(folder, error);
}

uint32_t stv_rom_read(uint32_t address, int size) {
    uint32_t value = 0;
    for (int i = 0; i < size; ++i, ++address) {
        uint32_t offset = address - 0x02000000u;
        uint8_t byte = 0xff;
        if (address < firmware.size()) byte = firmware[address];
        else if (offset < cartridge.size()) byte = cartridge[offset];
        value = (value << 8) | byte;
    }
    return value;
}
