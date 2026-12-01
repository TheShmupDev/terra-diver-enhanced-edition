// Included by video.cpp. Keep the rows already displayed when the SH-2 changes
// a tile, palette or scroll register before the end of the visible field.
extern bool terra_early_sprites;
void vdp2_compose_lines(Frame& frame, int first_line, int end_line);

extern uint64_t master_bus_time();

namespace {
Frame scanned_picture;
int scanned_lines;
uint16_t scanned_mode;

void before_display_write(const uint8_t* memory, uint32_t offset, uint32_t value, int size) {
    if (terra_early_sprites || g_cfg.interp || !g_vblanks) return;
    // A batch of translated instructions can cross HSYNC before the next device poll.
    const uint64_t now = master_bus_time();
    uint64_t elapsed_ns;
    const uint64_t beam = scanout_line_at(now, elapsed_ns);
    const uint64_t field_start = g_line_abs - g_line_abs % kLines;
    if (beam < field_start || beam >= field_start + kLines) return;
    const int line = int(beam - field_start);
    const uint16_t tv_mode = reg16(g_vdp2_regs, 0);
    const uint16_t geometry = tv_mode & 0xFF;
    if (scanned_mode != geometry) scanned_lines = 0;
    // VCounter advances at HSYNC. Active pixels start after the back porch:
    // 80 of 455 dot clocks in 352-wide mode, or 80 of 427 in 320-wide mode.
    const unsigned line_clocks = ntsc_raster::line_dots(geometry);
    const bool active_started = ntsc_raster::dots_since_hsync(elapsed_ns, line_clocks) >= 80;
    const int finished = line + int(active_started);
    if (finished <= scanned_lines || line >= display_lines()) return;
    const bool changing_display = memory == g_vdp2_regs && offset < 2;
    if (!(tv_mode & 0x8000) && !changing_display) return;
    if (mem_rd(memory, offset, size) == value) return;
    if (g_cfg.headless && g_cfg.agent_fd < 0 && g_cfg.shots.empty() && !movie_on() &&
        g_cfg.state_out.empty() && g_cfg.rewind.empty() && g_cfg.sync < 0) return;

    scanned_mode = geometry;
    vdp2_compose_lines(scanned_picture, scanned_lines, finished);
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

void vdp2_compose(Frame& picture) {
    const bool use_prefix = scanned_lines && scanned_mode == (reg16(g_vdp2_regs, 0) & 0xFF) &&
                            !terra_early_sprites && !g_cfg.interp;
    const int first_line = use_prefix ? scanned_lines : 0;
    vdp2_compose_lines(picture, first_line, vdp2_lines());
    if (use_prefix)
        std::copy_n(scanned_picture.px.begin(), size_t(scanned_rows()) * scanned_picture.w, picture.px.begin());
}
