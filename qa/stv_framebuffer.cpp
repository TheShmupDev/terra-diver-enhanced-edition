// Exercise the manual display commands through the same VDP1 bus as the cartridge.
#include "saturn.h"
#include "state.h"
#include "video.h"
#include <cstdio>
#include <cstdlib>

SaturnConfig g_cfg;
static SH2Context cpu;
SH2Context* g_cpu = &cpu;
uint8_t g_wram_h[0x100000], g_vdp2_cram[0x1000], g_vdp2_regs[0x200];
static uint64_t clocks;
static uint64_t dma_write_time = UINT64_MAX;
static unsigned ends;
uint64_t sat_now() { return clocks; }
uint64_t master_bus_time() { return clocks; }
uint64_t stv_sprite_dma_write_time() { return dma_write_time; }
extern void vdp1_before_cpu_write();
extern void stv_hold_sprite_bus(uint64_t ns);
uint64_t onchip_phi_ns(uint64_t cycles) { return cycles; }
uint64_t onchip_phi_clocks(uint64_t ns) { return ns; }
void scu_raise(int irq) { if (irq == IRQ_SPRITE_END) ++ends; }
void scu_frame_event(int) {}
void sat_trace(const char*, ...) {}
void stv_hold_bus(uint64_t ns) { clocks += ns; }
uint32_t sh2_crc32(const uint8_t*, size_t, uint32_t) { std::abort(); }
[[noreturn]] void sat_fatal(const char*, ...) { std::abort(); }
[[noreturn]] void state_fail(const char*) { std::abort(); }

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

int main() {
    vdp1_init();
    check(vdp1_reg_read(0x10, 2) == 0, "power-on reported a completed list");
    check(vdp1_dot(511, 255, false) == 0xffff && vdp1_fb_read(0x3fffe, 2) == 0xffff,
          "cold sprite planes differ from JUET");
    auto manual = [](int mode) { vdp1_reg_write(0x02, mode, 2); };
    auto swap = [&] { manual(3); vdp1_vblank_out(); };
    constexpr uint16_t first = 0x8210, second = 0xfc00, fill = 0x801f;
    vdp1_reg_write(0x06, fill, 2);
    vdp1_reg_write(0x0a, 1 << 9, 2); // erase the first eight dots on row zero
    vdp1_fb_write(0, first, 2);
    swap();
    vdp1_fb_write(0, second, 2);
    manual(3);
    manual(2);
    State pending;
    vdp1_state(pending);
    vdp1_vblank_out();
    check(vdp1_dot(0, 0, false) == first && vdp1_fb_read(0, 2) == second,
          "swap followed by erase changed the visible buffer");
    pending.loading = true;
    vdp1_state(pending);
    vdp1_vblank_out();
    check(vdp1_dot(0, 0, false) == first, "restoring the pending request changed the display");
    vdp1_vblank_out();
    check(vdp1_dot(0, 0, false) == fill, "manual erase did not reach the display");
    manual(2);
    swap();
    vdp1_vblank_out();
    check(vdp1_dot(0, 0, false) == second && vdp1_fb_read(0, 2) == fill,
          "erase followed by swap erased the new display");

    // EWLR chooses the first erase row. Each active scanline advances its
    // counter once, even when the requested rectangle is taller than the field.
    const auto erase_window = [&](uint16_t left, uint16_t right, uint16_t colour) {
        vdp1_reg_write(0x06, colour, 2);
        vdp1_reg_write(0x08, left, 2);
        vdp1_reg_write(0x0a, right, 2);
        manual(2);
        vdp1_vblank_out();
        vdp1_vblank_out();
    };
    erase_window(3, uint16_t((1 << 9) | 250), first);
    check(vdp1_dot(0, 226, false) == first && vdp1_dot(0, 227, false) == 0xffff,
          "224-line erase exceeded its field budget");
    g_vdp2_regs[1] = 0x10;
    erase_window(3, uint16_t((1 << 9) | 250), second);
    check(vdp1_dot(0, 242, false) == second && vdp1_dot(0, 243, false) == 0xffff,
          "240-line erase used the wrong field budget");
    g_vdp2_regs[1] = 0;
    erase_window(2 << 9, 2 << 9, fill);
    check(vdp1_dot(16, 0, false) == fill && vdp1_dot(17, 0, false) == fill &&
          vdp1_dot(18, 0, false) == 0xffff, "zero-width erase did not write exactly two words");
    erase_window(uint16_t((63 << 9) | 255), uint16_t((65 << 9) | 256), first);
    check(vdp1_dot(511, 255, false) == first && vdp1_dot(0, 255, false) == first &&
          vdp1_dot(7, 0, false) == first && vdp1_dot(8, 0, false) == 0xffff,
          "erase coordinates did not wrap in the framebuffer");

    vdp1_reg_write(0x00, 1, 2);  // In 8-bit mode each erase word holds two dots.
    erase_window(uint16_t((63 << 9) | 249), uint16_t((65 << 9) | 249), 0x5ca3);
    check(vdp1_dot(1022, 249, false) == 0x5c && vdp1_dot(1023, 249, false) == 0xa3 &&
          vdp1_dot(0, 249, false) == 0x5c && vdp1_dot(1, 249, false) == 0xa3,
          "8-bit erase did not preserve byte order across the end of the row");
    vdp1_reg_write(0x00, 0, 2);

    // A skipped command followed by END leaves COPR at byte 32 (register value 4).
    g_vdp1_vram[0] = 0x40;
    g_vdp1_vram[32] = 0x80;
    vdp1_reg_write(0x04, 1, 2);
    vdp1_tick(clocks += 100);
    check(ends == 1 && vdp1_reg_read(0x10, 2) == 2 && vdp1_reg_read(0x12, 2) == 0 &&
          vdp1_reg_read(0x14, 2) == 4, "draw completion altered previous-buffer status");
    swap();
    check(vdp1_reg_read(0x10, 2) == 1 && vdp1_reg_read(0x12, 2) == 4,
          "frame change did not latch the completed list");
    vdp1_reg_write(0x04, 1, 2);
    check(vdp1_reg_read(0x10, 2) == 1 && vdp1_reg_read(0x14, 2) == 0,
          "manual draw lost the previous buffer status or its starting address");
    swap();
    vdp1_tick(clocks += 100);
    check(ends == 1 && vdp1_reg_read(0x10, 2) == 0, "aborted list raised a draw-end interrupt");

    // Skipped commands take 16 clocks each. Observe the fetch cursor on
    // either side of a drawing service while a cartridge DMA writes VRAM.
    for (unsigned i = 0; i < 24; ++i) g_vdp1_vram[i * 32] = 0x40;
    g_vdp1_vram[24 * 32] = 0x80;
    vdp1_reg_write(0x04, 1, 2);
    // The original PTMR write schedules a visit at +1, then another at +264.
    // The 263-clock visit budget covers sixteen complete skipped commands.
    const auto cursor = [&](unsigned elapsed, unsigned expected) {
        dma_write_time = clocks + elapsed;
        vdp1_before_cpu_write();
        check(vdp1_reg_read(0x14, 2) == expected, "manual VDP1 fetch cursor differed from JUET");
    };
    cursor(0, 0);
    cursor(1, 64);
    cursor(262, 64);
    cursor(263, 64);
    cursor(264, 96);
    dma_write_time = UINT64_MAX;
    clocks += 288;
    vdp1_before_cpu_write();
    check(vdp1_reg_read(0x14, 2) == 96, "CPU write changed a completed list");

    // An upload that completes between visits leaves the next fetch on time.
    auto start = clocks;
    vdp1_reg_write(0x04, 1, 2);
    clocks = start + 40;
    stv_hold_sprite_bus(100);
    clocks = start + 264;
    vdp1_before_cpu_write();
    check(vdp1_reg_read(0x14, 2) == 96, "upload between visits postponed a fetch");

    // A transfer spanning the second visit forfeits its budget. Drawing
    // resumes at the third visit even though the bus became free earlier.
    start = clocks;
    vdp1_reg_write(0x04, 1, 2);
    clocks = start + 200;
    stv_hold_sprite_bus(100);
    clocks = start + 526;
    vdp1_before_cpu_write();
    check(vdp1_reg_read(0x14, 2) == 64, "VDP1 fetched a command during a blocked visit");
    ++clocks;
    vdp1_before_cpu_write();
    check(vdp1_reg_read(0x14, 2) == 96, "VDP1 missed the first visit after the upload");
}
