#include "board.h"
#include "enhanced.h"
#include "sh2_issue.h"
#include "../oubu_library.h"
#include "state.h"
#include "../player_state.h"
#include "transfer_timing.h"
#include "cabinet_clock.h"
#include "serial_eeprom.h"
#include "host.h"
#include "saturn.h"
#include "sound.h"
#include <algorithm>
#include <array>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;
uint8_t* terra_oubu_web_data();
bool stv_oubu = false;
namespace {
std::vector<uint8_t> cartridge, firmware;
SerialEeprom eeprom;
std::string save_path;
uint8_t sound_pins;
bool eeprom_dirty, backup_dirty;
std::array<uint8_t, 32768> backup;
unsigned save_delay;
CabinetClock cabinet_clock;
bool clock_dirty;

uint64_t clock_seconds() {
    return g_cfg.clock >= 0 ? uint64_t(g_cfg.clock) + sat_now() / 1000000000 : uint64_t(std::time(nullptr));
}

template<size_t N>
void restore(const fs::path& path, std::array<uint8_t, N>& bytes) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() != std::streamoff(N)) return;
    std::array<uint8_t, N> copy;
    in.seekg(0);
    if (in.read(reinterpret_cast<char*>(copy.data()), N)) bytes = copy;
}

template<size_t N>
void persist(const fs::path& path, const std::array<uint8_t, N>& bytes, bool& changed) {
    if (!changed) return;
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    auto temp = path;
    temp += "." + std::to_string(std::random_device{}()) + ".tmp";
    std::ofstream out(temp, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), N);
    out.close();
    if (out) fs::rename(temp, path, ec);
    if (out && !ec) changed = false;
    else {
        sat_note("Could not save ST-V cabinet memory.");
        fs::remove(temp, ec);
    }
}

bool load(const fs::path& path, uint32_t size, uint32_t crc, std::vector<uint8_t>& data) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != std::streamoff(size)) return false;
    data.resize(size);
    file.seekg(0);
    return file.read(reinterpret_cast<char*>(data.data()), size) && sh2_crc32(data.data(), size) == crc;
}
}

std::filesystem::path enhanced_data_track;
#include "enhanced_media.inc"

bool stv_open(const std::string& name, std::string& error) {
    fs::path cart = fs::u8path(name);
    auto folder = cart.parent_path();
    if (enhanced::active && enhanced_data_track.empty()) enhanced_data_track = imported_bullet_track(folder);
    if (!load(cart, 0x1200000, 0x2b73a5dau, cartridge) ||
        !load(folder / "firmware.bin", 0x80000, 0xd71bebaau, firmware)) {
        error = "Import sokyugrt.zip and stvbios.zip with port.py prepare-stv.";
        return false;
    }
    if (stv_oubu) {
        const auto &ship_folder = roster::library.empty() ? folder : roster::library;
        std::vector<uint8_t> ship;
        constexpr size_t art = 80 * 40 * 40;
        if (!load(ship_folder / "oubu.bin", art + 30, 0x734b324cu, ship)) {
            error = "The bundled Ōbu ship is missing or damaged.";
            return false;
        }
        std::vector<uint8_t> webs;
        if (!load(ship_folder / "oubu-web.bin", 160, 0x6fb40c0cu, webs)) {
            error = "The bundled Ōbu weapon data is missing or damaged.";
            return false;
        }
        std::copy(webs.begin(), webs.end(), terra_oubu_web_data());
        // Both players share the 80 JUET blue-ship frames and have separate palette banks.
        std::copy_n(ship.begin(), art, cartridge.begin() + 0xc05dc8);
        for (auto offset : {0xc059ca, 0xc05bca})
            std::copy(ship.begin() + art, ship.end(), cartridge.begin() + offset);
        // The firmware copies the resident web tables from the odd-byte ROM aperture.
        auto program_byte = [&](uint32_t address, uint8_t byte) {
            const auto off = 0x1000 + address - 0x06004000;
            cartridge[2 * off + 1] = cartridge[0x200000 + off] = cartridge[0x300000 + off] = byte;
        };
        // SLPS-01172 gives Ōbu the third pilot's eight shot lists.
        // Both Sega programs have matching lists and 12-byte projectile records.
        for (unsigned i = 0; i < 32; ++i) {
            auto src = 0x1000 + 0x0606f490 - 0x06004000 + i;
            program_byte(0x0606f470 + i, cartridge[2 * src + 1]);
        }
        program_byte(0x06062004, 0x04); // Ōbu movement, 4.5 pixels per tick (8.8)
        program_byte(0x06062005, 0x80);
        program_byte(0x06063fe7, 2); // second geometry, Ouka
        program_byte(0x06063ff5, 9); // PlayStation Ōbu lock capacity
        program_byte(0x06063ffd, 1); // Ōbu parameter in the PlayStation AC table
    }
    // On first power-up the JUET BIOS checks the cartridge header and programs
    // both copies of its settings. Later boots read the saved EEPROM below.
    eeprom = {};
    eeprom.bytes.fill(0xff);
    eeprom_dirty = backup_dirty = false;
    cabinet_clock = {};
    clock_dirty = false;
    save_delay = 0;
    constexpr char format[] = "BackUpRam Format";
    backup.fill(0);
    for (int i = 0; i < 64; ++i) backup[i] = format[i % 16];
    save_path = g_cfg.save;
    if (save_path.empty()) save_path = (fs::u8path(sat_data_dir()) / "TerraDiver" /
                                         (enhanced::active ? "enhanced.eep" : stv_oubu ? "stv-oubu.eep" : "stv.eep")).string();
    if (save_path != "-") {
        restore(fs::u8path(save_path), eeprom.bytes);
        restore(fs::u8path(save_path + ".bram"), backup);
        restore(fs::u8path(save_path + ".rtc"), cabinet_clock.bytes);
    }
    return true;
}

void stv_save() {
    if (save_path == "-" || player_state::protect_scores()) return;
    persist(fs::u8path(save_path), eeprom.bytes, eeprom_dirty);
    persist(fs::u8path(save_path + ".bram"), backup, backup_dirty);
    persist(fs::u8path(save_path + ".rtc"), cabinet_clock.bytes, clock_dirty);
}

void stv_clock_read(uint8_t* registers) {
    cabinet_clock.read(registers, clock_seconds());
}

void stv_clock_set(const uint8_t* registers) {
    cabinet_clock.set(registers, clock_seconds());
    clock_dirty = true;
    save_delay = 2;
}

void stv_backup_vblank() {
    if (enhanced::quick_boot) {
        // The cold BIOS temporarily fills work RAM with test patterns.
        // Stop at the first attract title or earlier if a credit is inserted.
        const auto scene = ld16(0x0608da80);
        if (scene == 0x0e09 || (scene >> 8) == 2 || (scene >> 8) == 10 || sat_vblanks() >= 2000) {
            enhanced::quick_boot = false;
            sat_note("Cabinet ready on refresh %llu", (unsigned long long)sat_vblanks());
        }
    }
    if (save_delay == 0) return;
    --save_delay;
    if (save_delay == 0 && save_path != "-") {
        stv_save();
        if (eeprom_dirty || backup_dirty || clock_dirty) save_delay = 60;
    }
}

void stv_boot(SH2Context& cpu) {
    // The cabinet runs the reset BIOS. It waits for CR1–CR4 to spell CDBLOCK.
    extern void cd_power_on_signature();
    cd_power_on_signature();
    stv_timing::remainder_ns[0] = stv_timing::remainder_ns[1] = 0;
    stv_timing::bus_remainder_ns = 0;
    sh2_issue::reset();
    stv_reset_io();
    sound_pins = 0x18;
    sh2_activate(sh2_module("FIRMWARE"));
    sh2_activate(sh2_module("DIAGNOSTICS"));
    sh2_activate(sh2_module("SERVICES"));
    cpu.r[15] = 0x06100000;
    cpu.imask = 15;
}

void stv_firmware_clock(SH2Context& cpu) {
    const uint32_t mode = cpu.r[4] & 1;
    const auto previous_mask = cpu.imask;
    cpu.imask = 15;
    // Before issuing CKCHG the BIOS stops the sound and slave processors
    // and walks 1,024 high-RAM addresses. The two JUET calls take 15,817
    // and 16,238 master clocks to reach the SMPC command write.
    const uint64_t command_at = sat_now() + onchip_phi_ns(16 * 1024);
    while (sat_now() < command_at) sh2_poll(cpu);
    // CKCHG resets the video hardware. In both JUET BIOS traces four fields
    // have sync while the master is asleep. The SMPC and RTC keep time even
    // during the part of the command when the video output loses sync.
    const uint64_t ready = sat_now() + 100000000;
    stv_video_clock_reset(ready - 4 * video_frame_ns());
    slave_off();
    sound_power(false);
    scsp_reset();
    while (sat_now() < ready) sh2_poll(cpu);
    st32(0x06000324, mode); // SYS_GETSYSCK
    const auto old_period = onchip_phi_ns(1000);
    onchip_set_clock(mode != 0);
    if (old_period != onchip_phi_ns(1000)) {
        // Allow the new dot clock to establish vertical sync before waking
        // the master. VDP2 comes out of reset in NTSC 224-line mode.
        const uint64_t vsync = stv_video_next_vsync();
        while (sat_now() < vsync) sh2_poll(cpu);
    }
    // The BIOS polls TVSTAT bit 2 (horizontal blank) at 00004452.
    while (!(ld16(0x25f80004) & 4)) sh2_poll(cpu);
    st16(0x25f80000, uint16_t(mode));
    cpu.imask = previous_mask;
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

uint32_t stv_backup_read(uint32_t address, int size) {
    uint32_t value = 0;
    for (int i = 0; i < size; ++i, ++address)
        value = (value << 8) | ((address & 1) ? backup[(address >> 1) & 0x7fff] : 0xff);
    return value;
}

void stv_backup_write(uint32_t address, uint32_t value, int size) {
    for (int i = 0; i < size; ++i, ++address) {
        if (!(address & 1)) continue;
        auto& cell = backup[(address >> 1) & 0x7fff];
        uint8_t byte = uint8_t(value >> (8 * (size - i - 1)));
        if (cell == byte) continue;
        if ((address & 0xffff) == 0x3d05)
            sat_trace("ST-V credits %u -> %u (caller %08X)", cell, byte, g_cpu->pr);
        cell = byte;
        backup_dirty = true;
        // Rankings and their checksum arrive through separate byte writes.
        // Flush once a whole field has passed without a change.
        save_delay = 2;
    }
}

uint8_t stv_pins(unsigned port, uint8_t output, uint8_t ddr) {
    uint8_t pins = (output | ~ddr) & 0x7f;
    uint8_t external = 0x7f;
    if (port == 0) {
        if (eeprom.drive(pins)) {
            eeprom_dirty = true;
            save_delay = 2;
        }
        external &= ~0x23;
    } else {
        uint8_t control = pins & 0x18;
        if ((control ^ sound_pins) & 8) scsp_reset();
        if (control != sound_pins) {
            sat_trace("ST-V sound reset pins %02X (data %02X, direction %02X, caller %08X)", control, output, ddr, g_cpu->pr);
            sound_power(control == 0);
        }
        sound_pins = control;
        external = 0x7e | eeprom.output();
    }
    return (output & ddr) | (external & ~ddr);
}

void stv_io_state(State& state);

void stv_board_state(State& state) {
    state(eeprom), state(backup), state(cabinet_clock.bytes), state(sound_pins);
    state(eeprom_dirty), state(backup_dirty), state(clock_dirty), state(save_delay);
    state(stv_timing::remainder_ns);
    stv_io_state(state);
    if (state.loading && state.pos == state.data.size()) {
        sh2_issue::reset();
        stv_timing::bus_remainder_ns = 0;
        return;
    }
    auto& p = sh2_issue::timing_state();
    p.serialize_pipeline(state);
    state(stv_timing::bus_remainder_ns);
    if (!state.loading || state.pos < state.data.size()) state(p.inhibit_interrupt);
    else p.inhibit_interrupt = false;
    if (enhanced::active) state(enhanced::reserve);
}
