// Exercise the actual translated lock routines for both players in either Sega build.
#include "saturn/sh2.h"
#include <array>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <stdexcept>

namespace p_soq { bool saturn_load_timing = true; }
void stv_firmware_clock(SH2Context&) { std::abort(); } // no BIOS calls in these routines

namespace {
#ifdef TERRA_STV
constexpr char module[] = "STV";
constexpr unsigned ship = 0x060bda24, active = 0x060bd9c0, cap = 0x06063ff4;
constexpr unsigned live = 0x060c1076, records = 0x060c10ac;
constexpr unsigned hosen = 0x0601d4fc, ouka = 0x0601c506;
constexpr unsigned trails = 0x060c0fb4;
constexpr unsigned allocate = 0x0601c33a, count = 0x0601c3ae, lookup = 0x0601e420, reset = 0x0601bf3e;
#else
constexpr char module[] = "SOQ";
constexpr unsigned ship = 0x060c55a8, active = 0x060c5540, cap = 0x0606d104;
constexpr unsigned live = 0x060c8bfa, records = 0x060c8c30;
constexpr unsigned hosen = 0x060205bc, ouka = 0x0601f5ca;
constexpr unsigned trails = 0x060c8b38;
constexpr unsigned allocate = 0x0601f3ce, count = 0x0601f442, lookup = 0x060214e0, reset = 0x0601ea7e;
#endif

void check(bool value, const char* label) {
    if (!value) throw std::runtime_error(label);
}

uint32_t call(uint32_t pc, uint32_t a0, uint32_t a1 = 0) {
    SH2Context c{};
    c.r[4] = a0;
    c.r[5] = a1;
    c.r[15] = 0x060ff000;
    c.budget = 100000;
    auto fn = sh2_lookup(pc);
    check(fn != nullptr, "missing native lock routine");
    fn(c);
    return c.r[0];
}

void run(bool converted, unsigned pilot, unsigned other) {
    unsigned limits[] = {pilot, other};
    st16(cap, converted ? 9 : 7);
    st32(ship, 2);
    st16(active, 0x0101);
    st32(records + 128, 0x11223344); // first original reticle
    st32(records + 128 + 16 * 96, 0x55667788); // first word following original reticles
    uint32_t pointers[2][9]{};
    for (unsigned p = 0; p < 2; ++p) {
        st16(live + 2 * p, limits[p]);
        for (unsigned i = 0; i < limits[p]; ++i) {
            auto ptr = call(allocate, p);
            check(ptr && !ld8(ptr), "expected a fresh lock record");
            pointers[p][i] = ptr;
            st32(ptr, 0x01000000);
            st32(ptr + 4, 0x00201000 + 256 * (10 * p + i));
            check(call(count, p) == i + 1, "lock count did not advance");
        }
        check(call(allocate, p) == 0, "a full web accepted another lock");
    }
    for (unsigned p = 0; p < 2; ++p) {
        auto last = pointers[p][limits[p] - 1];
        check(call(lookup, ld32(last + 4)) == 0xffffffff, "enemy lookup missed the last lock");
        st8(last + 2, 1);
        check(call(count, p) == limits[p] - 1, "released lock was counted");
        st8(last + 2, 0);
    }
    check(ld32(records + 128 + 16 * 96) == 0x55667788, "acquisition overflow into game RAM");
    for (unsigned p = 0; p < 2; ++p) {
        call(reset, 0, p);
        check(call(count, p) == 0, "web reset left targets active");
        if (!p) check(call(count, 1) == other, "P1 reset touched P2");
        for (unsigned i = 0; i < limits[p]; ++i)
            check(!ld8(pointers[p][i]), "stale target after reset");
    }
    check(ld32(records + 128) == 0x11223344, "target overflow into reticles");
    if (converted) {
        st32(records + 128 + 16 * 96, 0x55667788);
        for (unsigned p = 0; p < 2; ++p) {
            const unsigned start = 0x41000200 + p * 16 * 96;
            st32(start + 8 * 96 + 92, 0xf00d0000 + p);
            check(ld32(start) == ld32(records + 128 + p * 8 * 96), "original marker alias");
        }
        check(ld32(0x41000200 + 8 * 96 + 92) == 0xf00d0000, "P2 overwrote ninth P1 marker");
        check(ld32(records + 128 + 16 * 96) == 0x55667788, "ninth marker corrupted adjacent state");
    }
}
void projectiles(const char* file, bool switched) {
    for (unsigned i = 0; i < 32; i += 4) st32(trails + i, 0);
    std::array<unsigned char, 160> webs;
    std::ifstream in(file, std::ios::binary);
    check(bool(in.read(reinterpret_cast<char*>(webs.data()), webs.size())), "missing donor tables");
    st16(cap, 9);
    for (unsigned i = 0; i < webs.size(); ++i) st8(0x41001000 + i, webs[i]);
    constexpr unsigned entity = 0x060f0000, lock = 0x060f1000;
    for (unsigned p = 0; p < 2; ++p) {
        st16(live + 2 * p, 9);
        for (unsigned web : {6u, 7u}) {
            st16(live - 32 + 2 * p, (web == 6) != switched ? 1 : 2);
            for (unsigned i = 0; i < 9; ++i) {
                for (unsigned j = 0; j < 192; j += 4) st32(entity + j, 0);
                st16(entity + 0x72, i);
                st16(entity + 0x74, p);
                st16(entity + 0x78, web == 6 ? 2 : 0);
                st32(entity + 0x88, lock);
                call(web == 6 ? hosen : ouka, entity);
                std::printf("web %u %u %u %u %u %08x %08x %08x %04x %04x %04x\n",
                    p, web, i, ld8(entity + 2), ld8(entity + 0x98), ld32(entity + 0x4c),
                    ld32(entity + 0x50), ld32(entity + 0x54), ld16(entity + 0x5a),
                    ld16(entity + 0x5c), ld16(entity + 0x82));
            }
        }
    }
}
}

int main(int argc, char** argv) {
    sh2_activate(sh2_module(module));
    run(false, 6, 8);
    run(true, 9, 7);
    run(true, 6, 9);
    run(true, 9, 9);
    if (argc == 2) {
        projectiles(argv[1], false);
        projectiles(argv[1], true);
    }
    std::printf("%s lock allocation, release flags, lookup, reset and two-player isolation passed\n", module);
}
