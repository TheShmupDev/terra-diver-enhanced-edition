// Advance the command list on the VDP1 clock. The CPU streams sprite textures
// during active display, so each command must see VRAM at its own fetch time.
#ifndef TERRA_STATE_ARCADE
#include "saturn_timing.h"
#endif

static constexpr uint32_t list_done = 0x80000;
static uint32_t command_address = list_done, return_address, commands_fetched;
static uint64_t draw_start;
extern uint64_t master_bus_time();
#ifdef TERRA_STATE_ARCADE
// A framebuffer swap can start another list while an SCU transfer owns VRAM.
static uint64_t sprite_bus_busy_until;
#endif

static void draw(uint64_t now = sat_now()) {
#ifdef TERRA_STATE_ARCADE
    g_reg[EDSR] &= ~2u;
    g_reg[COPR] = 0;
#else
    g_reg[EDSR] = uint16_t((g_reg[EDSR] >> 1) & 1);
#endif
    if ((g_reg[TVMR] & 3) == 3) sat_fatal("VDP1: unsupported TVMR %04X", g_reg[TVMR]);
    g_fb8 = g_reg[TVMR] & 1;
    g_target = g_fb[g_draw_fb];
    g_hi_on[g_draw_fb] = g_reg[FBCR] & 8;
    g_hi_target = g_hi_on[g_draw_fb] ? g_hi[g_draw_fb] : nullptr;
    g_dil = (g_reg[FBCR] >> 2) & 1;
    if (g_cfg.interp)
        g_rec_cur.draws.push_back({g_sys_x, g_sys_y, g_ux0, g_uy0, g_ux1, g_uy1, g_local_x, g_local_y, {}});
#ifdef TERRA_RASTER_ROWS
    pending_quad.remaining = 0;
#endif
    command_address = commands_fetched = 0;
    return_address = list_done;
    g_draw_steps = g_draw_cycles = 0;
#ifndef TERRA_STATE_ARCADE
    // The frame swap and the first sprite fetch are separate events.
    // Effective phase measured against Rev A's live texture uploads in
    // 352-dot combat. Leave the swap and the CPU's VBlank edge in place.
    if (g_cfg.accurate_drive && !terra_early_sprites && !terra_timing::legacy_saturn_replay &&
        ld16(0x0608ffb8u) == 0x0602)
        now += onchip_phi_ns(2600);
    g_dta = 0;
#endif
    draw_start = now;
#ifdef TERRA_STATE_ARCADE
    draw_start = std::max(draw_start, sprite_bus_busy_until);
#endif
    g_draw_end = draw_start;
    completed_list = false;
    g_drawing = true;
    ++g_draws;
}

static uint32_t next_command(uint32_t address, uint16_t control, uint32_t& saved_return) {
    uint32_t next;
    const uint32_t link = (uint32_t(vw(address + 2)) << 3) & 0x7FFE0;
    switch ((control >> 12) & 3) {
    case 0: next = address + 32; break;
    case 1: next = link; break;
    case 2:
        if (saved_return == list_done) saved_return = (address + 32) & 0x7FFE0;
        next = link;
        break;
    case 3:
        next = saved_return == list_done ? address + 32 : saved_return;
        saved_return = list_done;
        break;
    }
    return next & 0x7FFE0;
}

static void advance_commands(uint64_t now) {
    while (command_address != list_done && now >= g_draw_end) {
#ifdef TERRA_RASTER_ROWS
        if (pending_quad.remaining) {
            pending_quad.draw_row();
            g_draw_end = draw_start + onchip_phi_ns(g_draw_cycles);
            continue;
        }
#endif
        const uint32_t address = command_address;
        const uint16_t control = vw(address);
        g_reg[COPR] = uint16_t(address >> 3);
        g_draw_cycles += 16;
        ++commands_fetched;
        if ((control & 0x8000) || commands_fetched >= 20000 || g_draw_steps >= kDrawSteps) {
            completed_list = (control & 0x8000) != 0;
            command_address = list_done;
#ifndef TERRA_STATE_ARCADE
            g_reg[LOPR] = g_reg[COPR];
#endif
            g_next_keys.clear();
        } else {
            const uint8_t* bytes = g_vdp1_vram + address;
            if (!(control & 0x4000)) {
#ifdef TERRA_RASTER_ROWS
                defer_sprite_rows = true;
#endif
                command(bytes, address);
#ifdef TERRA_RASTER_ROWS
                defer_sprite_rows = false;
#endif
                if (g_cfg.interp && !g_rec_cur.draws.empty()) {
                    RecCmd rc{};
                    rc.addr = address;
                    rc.key = address / 32 < g_next_keys.size() ? g_next_keys[address / 32] : 0;
                    std::copy_n(bytes, 32, rc.b);
                    g_rec_cur.draws.back().cmds.push_back(rc);
                }
            }
            command_address = next_command(address, control, return_address);
        }
        g_draw_end = draw_start + onchip_phi_ns(g_draw_cycles);
    }
}

void vdp1_before_cpu_write() {
    if (!g_drawing || command_address == list_done) return;
#ifdef TERRA_STATE_ARCADE
    extern uint64_t stv_sprite_dma_write_time();
    const uint64_t write_time = stv_sprite_dma_write_time();
    if (write_time != UINT64_MAX) {
        if (write_time < g_draw_end) return;
        // JUET's reference VDP1 services drawing in 263-clock intervals.
        // A texture DMA halfword may arrive between visits. Finish the
        // work due at the last visit before exposing the new texels.
        constexpr unsigned service_clocks = 263;
        const uint64_t elapsed = onchip_phi_clocks(write_time - draw_start);
        advance_commands(draw_start + onchip_phi_ns(elapsed - elapsed % service_clocks));
        return;
    }
#endif
    advance_commands(master_bus_time());
}

#ifdef TERRA_STATE_ARCADE
// The fractional VDP1 draw clock carries between command lists until reset.
void stv_reset_draw_fraction() { g_dta = 0; }

void stv_hold_sprite_bus(uint64_t ns) {
    extern void stv_hold_bus(uint64_t ns);
    const uint64_t now = master_bus_time();
    const uint64_t previous_end = sprite_bus_busy_until;
    sprite_bus_busy_until = std::max(previous_end, now + ns);
    if (g_drawing && command_address != list_done) {
        advance_commands(now);
        if (command_address != list_done) {
            const uint64_t pause = sprite_bus_busy_until - std::max(previous_end, now);
            draw_start += pause;
            g_draw_end += pause;
        }
    }
    stv_hold_bus(ns);
    sprite_bus_busy_until = previous_end;
}
#endif
