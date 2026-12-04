// Exercise the JUET cartridge-to-VDP1 transfer using the game's SCU registers.
#include "sh2_issue.h"
#include "saturn.h"
#include "state.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

SaturnConfig g_cfg;
uint8_t g_wram_l[1 << 20], g_wram_h[1 << 20];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
uint8_t g_vdp2_regs[0x200];
void controller_events_due() {}
bool stv_external_vblank() { return false; }
static SH2Context cpu;
SH2Context* g_cpu = &cpu;
static uint64_t clocks, register_write_latency;
static std::vector<uint64_t> write_times;
static uint32_t cartridge = 0x02000000, texture = 0x05c518c0;
static unsigned bytes = 80;
extern void stv_check_interrupt(SH2Context&);
extern uint64_t stv_sprite_dma_write_time();

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

uint64_t sat_now() { return clocks; }
uint64_t sh2_issue::peripheral_time(bool bus_write) { return clocks + (bus_write ? register_write_latency : 0); }
uint64_t onchip_phi_ns(uint64_t phi) { return phi; }
uint64_t onchip_phi_clocks(uint64_t time) { return time; }
uint32_t sh2_io_read(uint32_t address, int size) {
    check(size == 4 && address >= cartridge && address < cartridge + bytes, "unexpected cartridge read");
    return address ^ 0x12345678;
}
void sh2_io_write(uint32_t address, uint32_t value, int size) {
    const unsigned offset = unsigned(write_times.size()) * 2;
    check(size == 2 && address == texture + offset, "incorrect B-bus write address");
    const uint32_t word = (cartridge + (offset & ~3u)) ^ 0x12345678;
    check(value == ((offset & 2) ? (word & 0xffff) : (word >> 16)), "incorrect B-bus halfword");
    write_times.push_back(stv_sprite_dma_write_time());
}
void stv_hold_bus(uint64_t) {}
void stv_hold_sprite_bus(uint64_t) {}
void sh2_watch_store(uint32_t, uint32_t, int) { std::abort(); }
void sat_interrupt(SH2Context&, uint32_t, uint32_t) { std::abort(); }
uint32_t scu_dsp_read(uint32_t) { std::abort(); }
void scu_dsp_write(uint32_t, uint32_t) { std::abort(); }
void sat_trace(const char*, ...) {}
[[noreturn]] void state_fail(const char* message) {
    std::fprintf(stderr, "%s\n", message);
    std::abort();
}

static void start_transfer() {
    write_times.clear();
    scu_write(0x00, cartridge, 4);
    scu_write(0x04, texture, 4);
    scu_write(0x08, bytes, 4);
    scu_write(0x0c, 0x101, 4);  // advance the cartridge by four and VDP1 by two
    scu_write(0x14, 7, 4);
    scu_write(0x10, 0x101, 4);
}

static void check_completion(uint32_t source, uint32_t destination, unsigned size) {
    cartridge = source;
    texture = destination;
    bytes = size;
    const uint64_t end = clocks + register_write_latency + 4 * size;
    scu_write(0xa4, 0, 4);
    start_transfer();
    clocks += 128;
    scu_line(3);  // service part of the transfer before the next interrupt check
    clocks = end - 1;
    stv_check_interrupt(cpu);
    check(!(scu_read(0xa4, 4) & (1u << IRQ_DMA0)), "completion raised before the last sprite word");
    clocks = end;
    stv_check_interrupt(cpu);
    check((scu_read(0xa4, 4) & (1u << IRQ_DMA0)) && write_times.size() == bytes / 2,
          "sprite transfer missed its completion interrupt");
}

int main() {
    terra_timing::combat_active = true;
    start_transfer();
    clocks = 64;
    scu_line(1);
    const auto saved_writes = write_times.size();
    State mid;
    scu_state(mid);
    clocks = 320;
    scu_line(2);
    // The JUET trace publishes 17 halfwords on its first service, then 16.
    std::vector<uint64_t> expected(17, 0);
    expected.insert(expected.end(), 16, 127);
    expected.resize(bytes / 2, 254);
    check(write_times == expected, "incorrect texture service boundaries");
    check(scu_read(0x7c, 4) == 0 && (scu_read(0xa4, 4) & (1u << IRQ_DMA0)), "missing completion IRQ");

    mid.loading = true;
    scu_state(mid);
    write_times.resize(saved_writes);
    scu_line(2);
    check(write_times == expected, "restored transfer lost its service phase");

    // Older SCU chunks lack the initial byte counts for the three channels.
    mid.data.resize(mid.data.size() - 3 * sizeof(uint32_t));
    mid.pos = 0;
    scu_state(mid);
    write_times.resize(saved_writes);
    scu_line(2);
    check(write_times.size() == bytes / 2 && write_times[saved_writes] == 64 &&
          write_times[saved_writes + 17] == 191, "legacy transfer failed to resume");

    // The CPU has issued the start, but the SCU sees it four bus clocks later.
    register_write_latency = 4;
    check_completion(0x02c05dc8, 0x05c7f9c0, 0x640);
    check_completion(0x02c49598, 0x05c7ed40, 0x400);
    st32(0x0607c440 + 0x84, 0x22c05748);
    check_completion(0x02c49998, 0x05c7ed40, 0x400);
    st32(0x0607c440 + 0x84, 0x22be5cc8);
    check_completion(0x02c49998, 0x05c7ed40, 0x400);
    check_completion(0x02c49d98, 0x05c7ed40, 0x400);
}
