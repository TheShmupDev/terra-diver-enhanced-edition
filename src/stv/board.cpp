#include "board.h"
#include "transfer_timing.h"
#include "music.h"
#include "special_rank.h"
#include "cabinet_clock.h"
#include "host.h"
#include "saturn.h"
#include "sound.h"
#include <algorithm>
#include <array>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <vector>

namespace fs = std::filesystem;
uint8_t* terra_oubu_web_data();
bool stv_oubu = false;
namespace {
std::vector<uint8_t> cartridge, firmware;
std::array<uint8_t, 128> eeprom;
std::array<uint8_t, 8> outputs;
std::string save_path;
uint8_t direction, sound_pins;
bool dirty, backup_dirty;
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

// Microwire 93C45, organized as 64 big-endian words.
class SerialMemory {
    enum Mode { command, reading, writing, complete } mode = command;
    uint32_t bits = 0;
    int count = 0, address = 0;
    bool last_clock = false, enabled = false, write_all = false, dout = true;
    void store(uint16_t value) {
        if (!enabled) return;
        for (int index = 0; index < 64; ++index) {
            if (!write_all && index != address) continue;
            eeprom[2 * index] = uint8_t(value >> 8);
            eeprom[2 * index + 1] = uint8_t(value);
        }
        dirty = true;
        save_delay = 2;
    }
  public:
    void drive(uint8_t pins) {
        bool cs = pins & 4, clock = pins & 8, input = pins & 16;
        if (!cs) {
            count = 0;
            bits = 0;
            mode = command;
            dout = true;
        } else if (clock && !last_clock) {
            if (mode == reading) {
                dout = (eeprom[address * 2 + count / 8] >> (7 - count % 8)) & 1;
                if (++count == 16) { count = 0; address = (address + 1) & 63; }
            } else if (mode == writing) {
                bits = (bits << 1) | input;
                if (++count == 16) { store(uint16_t(bits)); mode = complete; }
            } else if (mode == command && (count || input)) {
                bits = (bits << 1) | input;
                if (++count == 9) {
                    address = bits & 63;
                    unsigned op = (bits >> 6) & 3;
                    write_all = false;
                    mode = complete;
                    if (op == 2) { mode = reading; dout = false; }
                    else if (op == 1) mode = writing;
                    else if (op == 3) store(0xffff);
                    else {
                        switch (address >> 4) {
                        case 0: enabled = false; break;
                        case 1: write_all = true; mode = writing; break;
                        case 2: write_all = true; store(0xffff); break;
                        case 3: enabled = true; break;
                        }
                    }
                    bits = count = 0;
                }
            }
        }
        last_clock = clock;
    }
    bool output() const { return dout; }
} serial;

// Z is the desktop autofire binding. Pulse the cabinet shot switch for two
// fields on and two off, starting at each player's press. Multiple I/O reads
// in one field see the same pulse, and holding A still gives a steady lock-on.
std::array<std::optional<uint64_t>, 2> autofire_start{};

uint8_t switches(unsigned player, uint16_t pad) {
    auto& start = autofire_start[player];
    if (pad & B_Z) {
        const auto field = sat_vblanks();
        if (!start || field < *start) start = field;
        if ((field - *start) % 4 < 2) pad |= B_A;
    } else {
        start.reset();
    }
    uint8_t down = 0;
    if (pad & 0x0400) down |= 0x01; // A
    if (pad & 0x0100) down |= 0x02; // B
    if (pad & 0x0200) down |= 0x04; // C
    if (pad & 0x2000) down |= 0x10;
    if (pad & 0x1000) down |= 0x20;
    if (pad & 0x8000) down |= 0x40;
    if (pad & 0x4000) down |= 0x80;
    return uint8_t(~down);
}
}

bool stv_open(const std::string& name, std::string& error) {
    fs::path cart = fs::u8path(name);
    auto folder = cart.parent_path();
    if (!load(cart, 0x1200000, 0x2b73a5dau, cartridge) ||
        !load(folder / "firmware.bin", 0x80000, 0xd71bebaau, firmware)) {
        error = "Import sokyugrt.zip and stvbios.zip with port.py prepare-stv.";
        return false;
    }
    if (stv_rank::enabled) {
        std::vector<uint8_t> rules;
        if (!load(folder / "special-rank.bin", stv_rank::tables.size(), 0x70404256u, rules)) {
            error = "Import the PlayStation Special Mode rank tables with port.py prepare-playstation.";
            return false;
        }
        std::copy(rules.begin(), rules.end(), stv_rank::tables.begin());
    }
    if (stv_arranged_music && !stv_music_open(folder / "music")) {
        error = "Import the PlayStation soundtrack using tools/arranged_music.py.";
        return false;
    }
    if (stv_oubu) {
        std::vector<uint8_t> ship;
        constexpr size_t art = 80 * 40 * 40;
        if (!load(folder / "oubu.bin", art + 30, 0x734b324cu, ship)) {
            error = "Import the PlayStation Ōbu ship with port.py prepare-playstation.";
            return false;
        }
        std::vector<uint8_t> webs;
        if (!load(folder / "oubu-web.bin", 160, 0x6fb40c0cu, webs)) {
            error = "Reimport the PlayStation disc to prepare the Ōbu web parameters.";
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
    std::vector<uint8_t> factory;
    if (!load(folder / "cabinet.bin", 128, 0x9fe34529u, factory)) {
        error = "The factory cabinet settings are missing or invalid. Run port.py prepare-stv again.";
        return false;
    }
    std::copy(factory.begin(), factory.end(), eeprom.begin());
    dirty = backup_dirty = false;
    cabinet_clock = {};
    clock_dirty = false;
    save_delay = 0;
    constexpr char format[] = "BackUpRam Format";
    backup.fill(0);
    for (int i = 0; i < 64; ++i) backup[i] = format[i % 16];
    save_path = g_cfg.save;
    if (save_path.empty()) save_path = (fs::u8path(sat_data_dir()) / "TerraDiver" /
                                         (stv_rank::enabled ? (stv_oubu ? "stv-oubu-special.eep" : "stv-special.eep") :
                                            (stv_oubu ? "stv-oubu.eep" : "stv.eep"))).string();
    if (save_path != "-") {
        restore(fs::u8path(save_path), eeprom);
        restore(fs::u8path(save_path + ".bram"), backup);
        restore(fs::u8path(save_path + ".rtc"), cabinet_clock.bytes);
    }
    return true;
}

void stv_save() {
    if (save_path == "-") return;
    persist(fs::u8path(save_path), eeprom, dirty);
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
    if (save_delay == 0) return;
    --save_delay;
    if (save_delay == 0 && save_path != "-") {
        stv_save();
        if (dirty || backup_dirty || clock_dirty) save_delay = 60;
    }
}

void stv_boot(SH2Context& cpu) {
    // The cabinet runs the reset BIOS. It waits for CR1–CR4 to spell CDBLOCK.
    extern void cd_power_on_signature();
    cd_power_on_signature();
    stv_timing::remainder_ns[0] = stv_timing::remainder_ns[1] = 0;
    autofire_start = {};
    direction = 0xff;
    outputs.fill(0xff);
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

uint32_t stv_io_read(uint32_t address, int size) {
    uint16_t held[2]{};
    smpc_local_pads(held, 2);
    uint32_t result = 0;
    for (int i = 0; i < size; ++i, ++address) {
        uint8_t value = 0xff;
        if (address & 1) {
            unsigned port = (address >> 1) & 63;
            if (port == 8) value = direction;
            else {
                port &= 7;
                if (port == 3) value = 0; // Unconnected output port, pulled low on the cabinet.
                if (port < 2) value = switches(port, held[port]);
                if (port == 2) {
                    // The cabinet has one active-low operator panel shared by both players.
                    const bool test = held[0] & 0x0008;
                    const bool service = held[0] & 0x0080;
                    if (test && service) value &= ~0x80;
                    else if (test) value &= ~0x04;
                    else if (service) value &= ~0x08;
                    for (int player = 0; player < 2; ++player) {
                        if (held[player] & 0x0800) value &= ~(0x10 << player);
                        if (held[player] & 0x0040) value &= ~(1 << player); // X inserts a coin
                    }
                }
                if (!(direction & (1 << port))) value &= outputs[port];
            }
        }
        result = (result << 8) | value;
    }
    return result;
}

void stv_io_write(uint32_t address, uint32_t value, int size) {
    for (int i = 0; i < size; ++i, ++address) {
        if (!(address & 1)) continue;
        unsigned port = (address >> 1) & 63;
        uint8_t byte = uint8_t(value >> (8 * (size - 1 - i)));
        if (port < 8) outputs[port] = byte;
        if (port == 8) direction = byte;
    }
}

uint8_t stv_pins(unsigned port, uint8_t output, uint8_t ddr) {
    uint8_t pins = (output | ~ddr) & 0x7f;
    uint8_t external = 0x7f;
    if (port == 0) {
        serial.drive(pins);
        external &= ~0x23;
    } else {
        uint8_t control = pins & 0x18;
        if ((control ^ sound_pins) & 8) scsp_reset();
        if (control != sound_pins) {
            sat_trace("ST-V sound reset pins %02X (data %02X, direction %02X, caller %08X)", control, output, ddr, g_cpu->pr);
            sound_power(control == 0);
        }
        sound_pins = control;
        external = 0x7e | serial.output();
    }
    return (output & ddr) | (external & ~ddr);
}
