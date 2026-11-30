#include "saturn/sh2.h"
#include <array>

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
