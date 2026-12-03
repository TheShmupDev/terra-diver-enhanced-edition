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
static unsigned ends;
uint64_t sat_now() { return clocks; }
uint64_t master_bus_time() { return clocks; }
uint64_t stv_vdp1_write_time() { return clocks; }
uint64_t onchip_phi_ns(uint64_t cycles) { return cycles; }
void scu_raise(int irq) { if (irq == IRQ_SPRITE_END) ++ends; }
void scu_frame_event(int) {}
void sat_trace(const char*, ...) {}
void stv_hold_bus(uint64_t) { std::abort(); }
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
}
