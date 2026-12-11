// Included by video.cpp. Keep the rows already displayed when the SH-2 changes
// a tile, palette or scroll register before the end of the visible field.
#include "desktop/hud_stock_text.h"
extern bool terra_early_sprites;
void vdp2_compose_lines(Frame& frame, int first_line, int end_line, bool display_enabled);

#ifdef TERRA_ARCADE_VIDEO
#include "sh2_issue.h"
#endif
extern uint64_t master_bus_time();

namespace {
Frame scanned_picture;
int scanned_lines;
uint16_t scanned_mode;

// An active row latches its colours and tile data after the horizontal back
// porch. CPU writes can cross this boundary between scheduler polls.
int visible_rows_started(uint16_t geometry) {
#ifdef TERRA_ARCADE_VIDEO
    // The SH-2 write can reach VDP2 after the beam crosses into active display
    // within the same scheduler slot. The scanned row keeps its old contents.
    const uint64_t now = sh2_issue::peripheral_time(true);
#else
    const uint64_t now = master_bus_time();
#endif
    uint64_t elapsed_ns;
    const uint64_t beam = scanout_line_at(now, elapsed_ns);
    const uint64_t field_start = g_line_abs - g_line_abs % kLines;
    if (beam < field_start) return 0;
    if (beam >= field_start + display_lines()) {
#ifdef TERRA_ARCADE_VIDEO
        if (terra_early_sprites) return display_lines();
#endif
        return 0;
    }
    const int line = int(beam - field_start);
    const unsigned dots = ntsc_raster::line_dots(geometry);
    return line + int(ntsc_raster::dots_since_hsync(elapsed_ns, dots) >= 80);
}

// The compositor takes the display state separately because the ST-V VDP2
// samples DISP at the start of active scanout. TVMD retains the written bit.
void compose_rows(Frame& frame, int first, int end) {
#ifdef TERRA_ARCADE_VIDEO
    vdp2_compose_lines(frame, first, end, display_enabled());
#else
    vdp2_compose_lines(frame, first, end, (reg16(g_vdp2_regs, 0) & 0x8000) != 0);
#endif
}

#ifdef TERRA_ARCADE_VIDEO
#include "stv/preview_scanout.inc"

// Writing SCYN2 or SCYN3 reloads the running vertical counter, including
// writes of the same value. Keep the origin of each physical scanline for
// both live and deferred composition. Double-density rows advance twice.
std::array<std::array<uint8_t, 256>, 2> scroll_reset_rows{};
void reload_scroll_counter(uint32_t offset, int size) {
    if (offset >= 0x98 || offset + size <= 0x92) return;
    // A map change may have closed the field before the HUD scroll write.
    if (scanned_lines >= display_lines() ||
        (!background_writes.empty() && background_writes.back().rows >= display_lines())) return;
    const int row = visible_rows_started(g_vdp2_regs[1]);
    if (row <= 0 || row >= display_lines()) return;
    for (unsigned screen = 0; screen < 2; ++screen) {
        const unsigned address = 0x92 + screen * 4;
        if (offset < address + 2 && offset + size > address)
            std::fill(scroll_reset_rows[screen].begin() + row, scroll_reset_rows[screen].end(), uint8_t(row));
    }
}
#endif

void before_display_write(const uint8_t* memory, uint32_t offset, uint32_t value, int size) {
    if (g_cfg.interp || !g_vblanks) return;
#ifndef TERRA_ARCADE_VIDEO
    if (terra_early_sprites) return;
#endif
    const uint16_t tv_mode = reg16(g_vdp2_regs, 0);
    const uint16_t geometry = tv_mode & 0xFF;
    if (scanned_mode != geometry) scanned_lines = 0;
    int finished = visible_rows_started(geometry);
    if (!finished || (!terra_early_sprites && finished <= scanned_lines)) return;
    const bool changing_display = memory == g_vdp2_regs && offset < 2;
    if (!(tv_mode & 0x8000) && !changing_display) {
#ifdef TERRA_ARCADE_VIDEO
        if (!terra_early_sprites || background_writes.empty()) return;
#else
        return;
#endif
    }
    if (g_cfg.headless && g_cfg.agent_fd < 0 && g_cfg.shots.empty() && !movie_on() &&
        g_cfg.state_out.empty() && g_cfg.rewind.empty() && g_cfg.sync < 0) return;

    const uint32_t previous = mem_rd(memory, offset, size);
    if (previous == value) return;
#ifdef TERRA_ARCADE_VIDEO
    // After the Stage 6 midboss JUET switches NBG0 from one-word to
    // two-word tile entries before the new map has finished transferring.
    // Finish the picture with the outgoing map and HUD. The guest can
    // continue writing the new layout for the next field.
    constexpr unsigned pncn0 = 0x30, one_word = 0x8000, map_and_hud = (1u << 0) | (1u << 3);
    if (memory == g_vdp2_regs && offset == pncn0 && size == 2 &&
        (previous & one_word) && !(value & one_word) &&
        (reg16(g_vdp2_regs, 0x20) & map_and_hud) == map_and_hud)
        finished = display_lines();
    if (terra_early_sprites) {
        // Colour RAM already has a per-line history for both sprite modes.
        if (memory != g_vdp2_cram) {
            const int row = background_writes.empty() ? finished : std::max<int>(finished, background_writes.back().rows);
            background_writes.push_back({offset, previous, uint16_t(row), uint8_t(size),
                                         memory == g_vdp2_regs, display_latched});
        }
        return;
    }
#endif
    scanned_mode = geometry;
    // The beam latches these rows before vblank_in increments the field number.
    terra_hud_stock::begin_field(g_vblanks + 1);
    compose_rows(scanned_picture, scanned_lines, finished);
    scanned_lines = finished;
}

int scanned_rows() {
    const bool double_density = (scanned_mode & 0xC0) == 0xC0;
    return scanned_lines * (double_density ? 2 : 1);
}

void scanout_state(State& state) {
    if (state.loading && state.pos == state.data.size()) {
        scanned_lines = 0;
        return;
    }
    state(scanned_lines);
    if (!scanned_lines) return;
    state(scanned_mode);
    state(scanned_picture.w);
    if (scanned_lines < 0 || scanned_lines > 240 ||
        (scanned_picture.w != 320 && scanned_picture.w != 352 &&
         scanned_picture.w != 640 && scanned_picture.w != 704))
        state_fail("invalid Saturn scanout dimensions");
    const size_t pixels = size_t(scanned_rows()) * scanned_picture.w;
    if (state.loading) scanned_picture.px.resize(pixels);
    state.raw(scanned_picture.px.data(), pixels * sizeof(uint32_t));
}
} // namespace

#ifdef TERRA_ARCADE_VIDEO
int stv_scroll_reset_row(unsigned screen, int line) {
    return scroll_reset_rows[screen][line];
}
#endif

void vdp2_compose(Frame& picture) {
    terra_hud_stock::begin_field(g_vblanks);
#ifdef TERRA_ARCADE_VIDEO
    if (terra_early_sprites && !g_cfg.interp && !background_writes.empty()) {
        compose_preview(picture);
        return;
    }
#endif
    const bool use_prefix = scanned_lines && scanned_mode == (reg16(g_vdp2_regs, 0) & 0xFF) &&
                            !terra_early_sprites && !g_cfg.interp;
    const int first_line = use_prefix ? scanned_lines : 0;
    compose_rows(picture, first_line, vdp2_lines());
    if (use_prefix)
        std::copy_n(scanned_picture.px.begin(), size_t(scanned_rows()) * scanned_picture.w, picture.px.begin());
}
