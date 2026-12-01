// The games publish their next sprite list by changing the jump at VRAM 0.
// Draw that list into a host-only plane. The guest's framebuffer, drawing
// clock, interrupt and command cursor must all remain on the original field.
static bool preview_combat_list() {
#ifdef TERRA_ARCADE_VIDEO
    const bool playing = ld8(0x0608DA80) == 6; // JUET combat scene
#else
    const bool playing = ld16(0x0608FFB8) == 0x0602; // Rev A combat dispatcher
#endif
    if (!playing || g_cfg.sync >= 0 || g_reg[TVMR] || g_reg[FBCR] || g_reg[PTMR] != 2 ||
        g_hi_target || g_fb8 || vw(0) != 0x5000 || !g_erase_field) return false;

    // Use the same contents and erase rectangle as the upcoming automatic swap.
    std::copy_n(g_fb[g_draw_fb ^ 1], 512 * 256, g_ifb);
    const int left = ((g_reg[EWLR] >> 9) & 127) * 8;
    const int right = std::min(512, ((g_reg[EWRR] >> 9) & 127) * 8);
    if (left < right)
        for (int y = g_reg[EWLR] & 511; y <= (g_reg[EWRR] & 511) && y < 256; ++y)
            std::fill(g_ifb + y * 512 + left, g_ifb + y * 512 + right, g_reg[EWDR]);

    // command() shares the clip registers and pixel-cost counters with VDP1.
    // Preserve them even when a list has no reachable end or exceeds its budget.
    const auto clip = std::array{g_sys_x, g_sys_y, g_ux0, g_uy0, g_ux1, g_uy1, g_local_x, g_local_y};
    const auto steps = g_draw_steps, cycles = g_draw_cycles;
    const auto fraction = g_dta;
    auto* target = g_target;
    g_target = g_ifb;
    g_draw_steps = g_draw_cycles = g_dta = 0;
    uint32_t address = 0, saved_return = list_done;
    bool complete = false;
    for (unsigned n = 0; n < 20000 && g_draw_steps < kDrawSteps; ++n) {
        const uint16_t control = vw(address);
        if (control & 0x8000) { complete = true; break; }
        if (!(control & 0x4000)) command(g_vdp1_vram + address, address);
        address = next_command(address, control, saved_return);
    }
    g_target = target;
    g_draw_steps = steps;
    g_draw_cycles = cycles;
    g_dta = fraction;
    g_sys_x = clip[0]; g_sys_y = clip[1];
    g_ux0 = clip[2]; g_uy0 = clip[3]; g_ux1 = clip[4]; g_uy1 = clip[5];
    g_local_x = clip[6]; g_local_y = clip[7];
    return complete;
}
