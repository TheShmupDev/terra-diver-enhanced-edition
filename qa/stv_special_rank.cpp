// Run PlayStation reference cases against the actual translated JUET rank routines.
#include "saturn/sh2.h"
#include "../src/stv/special_rank.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>

void stv_firmware_clock(SH2Context&) { std::abort(); }

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    auto& donor = stv_rank::tables;
    if (!file.read(reinterpret_cast<char*>(donor.data()), donor.size())) return 2;
    sh2_activate(sh2_module("STV"));
    stv_rank::enabled = true;
    for (unsigned level = 0; level < 6; ++level) st8(0x06061eb0 + level, donor[72 + level]);
    char operation;
    unsigned address, value, checks = 0;
    while (std::scanf(" %c %x %x", &operation, &address, &value) == 3) {
        switch (operation) {
        case 'B': st8(address, value); break;
        case 'H': st16(address, value); break;
        case 'W': st32(address, value); break;
        case 'C': {
            auto fn = sh2_lookup(address);
            if (!fn) return 3;
            SH2Context c{};
            c.r[15] = 0x060ff000;
            c.budget = 10000;
            fn(c);
            break;
        }
        case 'R':
            if (ld32(address) != value) {
                std::fprintf(stderr, "Read %u at %08x expected %u, got %u\n", checks, address, value, ld32(address));
                return 1;
            }
            ++checks;
            break;
        default: return 2;
        }
    }
    std::printf("%u matching ST-V rank reads\n", checks);
    return checks ? 0 : 2;
}
