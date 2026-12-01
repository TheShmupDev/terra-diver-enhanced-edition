#include "saturn/sh2.h"
#include <array>

#ifdef TERRA_MACHINE_BUS
#include "combat_timing.h"
#ifndef TERRA_STV
namespace p_soq { extern bool saturn_load_timing; }
#endif
extern SH2Context* g_cpu;
uint64_t onchip_phi_ns(uint64_t clocks);
#endif

uint32_t terra_cpu_io_read(uint32_t address, int size) {
#ifdef TERRA_MACHINE_BUS
    // On an SH-2 read the SCU fills the entire 32-bit data bus, including
    // for byte and word instructions. Each halfword from the SCSP takes
    // 24 clocks. The stage sound-bank scan reads individual bytes this way.
    const uint32_t physical = address & 0x07ffffffu;
    if (address < 0x40000000u && physical >= 0x05a00000u && physical < 0x05b01000u &&
        terra_timing::combat_active && !g_cpu->cpu) {
#ifdef TERRA_STV
        constexpr unsigned clocks = 2 * 24;
#else
        // Keep the shorter transfers used by recordings made with --fast-drive.
        const unsigned clocks = (p_soq::saturn_load_timing || size == 4) ? 2 * 24 : 24;
#endif
        const unsigned units = (onchip_phi_ns(clocks) * terra_timing::units_per_slot + 200) / 400;
        terra_timing::advance(*g_cpu, units);
    }
#endif
    return sh2_io_read(address, size);
}

#if defined(TERRA_HAS_SDL) && !defined(TERRA_STV)
uint16_t terra_combat_pad(unsigned port, uint16_t buffered);
#endif

namespace p_soq {
uint16_t read_pad_packet(uint32_t packet_address, unsigned port) {
    const uint32_t button_address = packet_address + 2;
    const uint16_t buffered = ld16(button_address);
#if defined(TERRA_HAS_SDL) && !defined(TERRA_STV)
    // Only a connected two-byte digital pad qualifies. The game still
    // decodes button edges, locks and remaps from the word we return.
    if (ld16(packet_address) == 0x0002 && port < 2) {
        const uint16_t current = terra_combat_pad(port, buffered);
        // Movement reads this same RAM packet directly later in the update.
        // Publish one consistent sample for it and for the game's edge detector.
        if (current != buffered)
            st16(button_address, current);
        return current;
    }
#endif
    return buffered;
}
} // namespace p_soq

namespace {
struct StageSignature {
    uint32_t prefix_crc;
    uint32_t image_crc;
};
constexpr StageSignature stages[] = {
#include "stage-signatures.inc"
};
constexpr uint32_t stage_base = 0x060E0000;
constexpr uint32_t stage_end = 0x06100000;

// The code prefix identifies the overlay even after the game modifies its data.
const SH2Module* find_loaded_stage() {
    std::array<uint8_t, 64> prefix;
    if (!sh2_mem_read(stage_base, prefix.data(), prefix.size()))
        return nullptr;

    const uint32_t prefix_crc = sh2_crc32(prefix.data(), prefix.size());
    for (const auto& stage : stages) {
        if (stage.prefix_crc != prefix_crc)
            continue;
        for (int index = 0; index < g_sh2_nmodules; ++index) {
            const SH2Module* module = g_sh2_modules[index];
            if (module->base == stage_base && module->crc == stage.image_crc)
                return module;
        }
    }
    return nullptr;
}
} // namespace

// A stage can call offset zero and return normally. Its code remains loaded
// while its writable data changes, invalidating a checksum of the entire image.
void terra_call(SH2Context& cpu, uint32_t address) {
    const uint32_t physical = address & 0x1FFFFFFFu;
#ifdef TERRA_STV
    // The cabinet firmware changes the data following its RAM service table.
    // Calls to its first service return normally even after its image CRC changes.
    if (physical == 0x06000C00u || physical == 0x06010000u) {
        if (auto service = sh2_lookup(physical)) {
            service(cpu);
            return;
        }
    }
#endif
    if (physical >= stage_base && physical < stage_end) {
        if (const SH2Module* stage = find_loaded_stage()) {
            sh2_activate(stage);
            if (auto function = sh2_lookup(physical)) {
                function(cpu);
            } else {
                sh2_call_unknown(cpu, physical);
            }
            return;
        }
    }
    sh2_call(cpu, address);
}
