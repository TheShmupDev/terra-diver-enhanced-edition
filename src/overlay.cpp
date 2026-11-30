#include "saturn/sh2.h"
#include <array>

#if defined(TERRA_HAS_SDL) && !defined(TERRA_STV)
uint16_t terra_combat_pad(unsigned port, uint16_t buffered);
#endif

namespace p_soq {
uint16_t read_pad_packet(uint32_t packet, unsigned port) {
    const uint16_t buffered = ld16(packet + 2);
#if defined(TERRA_HAS_SDL) && !defined(TERRA_STV)
    // Only a connected two-byte digital pad qualifies. The game still
    // decodes button edges, locks and remaps from the word we return.
    if (ld16(packet) == 0x0002 && port < 2) {
        const uint16_t current = terra_combat_pad(port, buffered);
        // Movement reads this same RAM packet directly later in the update.
        // Publish one consistent sample for it and for the game's edge detector.
        if (current != buffered) st16(packet + 2, current);
        return current;
    }
#endif
    return buffered;
}
}

namespace {
struct StageSignature {
    uint32_t prefix_crc;
    uint32_t image_crc;
};
constexpr StageSignature stages[] = {
#include "stage-signatures.inc"
};
constexpr uint32_t stage_base = 0x060E0000;
}

// A stage can call offset zero and return normally. Its code remains loaded
// while its writable data changes, invalidating a checksum of the entire image.
void terra_call(SH2Context& cpu, uint32_t address) {
    const uint32_t physical = address & 0x1FFFFFFFu;
#ifdef TERRA_STV
    // The cabinet firmware changes the data following its RAM service table.
    // Calls to its first service return normally even after its image CRC changes.
    if (physical == 0x06000C00u || physical == 0x06010000u) {
        if (auto service = sh2_lookup(physical)) { service(cpu); return; }
    }
#endif
    if (physical >= stage_base && physical < 0x06100000u) {
        std::array<uint8_t, 64> code;
        if (sh2_mem_read(stage_base, code.data(), code.size())) {
            const uint32_t signature = sh2_crc32(code.data(), code.size());
            for (const auto& stage : stages) {
                if (signature != stage.prefix_crc) continue;
                for (int i = 0; i < g_sh2_nmodules; ++i) {
                    const SH2Module* module = g_sh2_modules[i];
                    if (module->crc != stage.image_crc || module->base != stage_base) continue;
                    sh2_activate(module);
                    if (auto function = sh2_lookup(physical)) {
                        function(cpu);
                        return;
                    }
                    sh2_call_unknown(cpu, physical);
                    return;
                }
            }
        }
    }
    sh2_call(cpu, address);
}
