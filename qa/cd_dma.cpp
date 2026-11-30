// Exercise the same SCU registers and state chunk as the game with a counted CD FIFO.
#include "saturn.h"
#include "state.h"
#include <cstdio>
#include <cstdlib>

SaturnConfig g_cfg;
uint8_t g_wram_l[1 << 20], g_wram_h[1 << 20];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
static uint64_t clocks;
static uint32_t reads;
static constexpr uint32_t fifo = 0x05818000, dest = 0x06000000;

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

uint64_t sat_now() { return clocks; }
uint64_t onchip_phi_ns(uint64_t phi) { return phi; }
uint64_t onchip_phi_clocks(uint64_t time) { return time; }
uint32_t sh2_io_read(uint32_t addr, int size) {
    check(addr == fifo && size == 4, "unexpected FIFO access");
    return ++reads;
}
void sh2_io_write(uint32_t, uint32_t, int) { std::abort(); }
void sh2_watch_store(uint32_t, uint32_t, int) { std::abort(); }
void sat_interrupt(SH2Context&, uint32_t, uint32_t) { std::abort(); }
uint32_t scu_dsp_read(uint32_t) { std::abort(); }
void scu_dsp_write(uint32_t, uint32_t) { std::abort(); }
void sat_trace(const char*, ...) {}
[[noreturn]] void state_fail(const char* message) {
    std::fprintf(stderr, "%s\n", message);
    std::abort();
}

static void start(unsigned level, uint32_t dst, uint32_t bytes) {
    const uint32_t base = level * 0x20;
    scu_write(base, fifo, 4);
    scu_write(base + 4, dst, 4);
    scu_write(base + 8, bytes, 4);
    scu_write(base + 12, 2, 4);       // fixed source, increment destination by four
    scu_write(base + 20, 0x107, 4);   // software start, update destination register
    scu_write(base + 16, 0x101, 4);
}

int main() {
    g_cfg.accurate_drive = true;
    start(1, dest + 0x100, 4);
    start(0, dest, 12);
    check(scu_read(0x7c, 4) == 0x10110 && reads == 0, "channels did not start busy");
    clocks = 15;
    check(scu_read(0x7c, 4) == 0x10110 && reads == 0, "early FIFO read");
    clocks = 16;
    scu_line(1);
    check(reads == 1 && ld32(dest) == 1 && ld32(dest + 0x100) == 0, "priority or word timing");
    check(scu_read(0xa4, 4) == 0 && scu_read(4, 4) == dest, "early interrupt or writeback");

    State saved;
    scu_state(saved);
    scu_write(0x60, 1, 4);
    clocks = 32;
    check(scu_read(0x7c, 4) == 0 && reads == 1, "stopped transfer continued");
    saved.loading = true;
    scu_state(saved);
    clocks = 48;
    check(scu_read(0x7c, 4) == 0x100 && reads == 3, "restored transfer did not complete");
    check(scu_read(0xa4, 4) == (1u << IRQ_DMA0) && scu_read(4, 4) == dest + 12,
          "completion interrupt or writeback missing");
    clocks = 64;
    check(scu_read(0x7c, 4) == 0 && ld32(dest + 0x100) == 4, "queued transfer did not complete");
    check(scu_read(0xa4, 4) == ((1u << IRQ_DMA0) | (1u << IRQ_DMA1)), "second interrupt missing");
    return 0;
}
