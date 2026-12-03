// The low-lag sprite buffer is selected at VBlank. Keep the VDP2 writes
// that crossed the beam so those sprites can use each row's original background.
struct BackgroundWrite {
    uint32_t offset;
    uint32_t previous;
    uint16_t rows;
    uint8_t width;
    bool registers;
    bool display_was_enabled;
};

static std::vector<BackgroundWrite> background_writes;

static void exchange_background_write(BackgroundWrite& change) {
    auto* memory = change.registers ? g_vdp2_regs : g_vdp2_vram;
    const uint32_t current = mem_rd(memory, change.offset, change.width);
    const uint8_t geometry = g_vdp2_regs[1];
    mem_wr(memory, change.offset, change.previous, change.width);
    change.previous = current;
    if (change.registers && change.offset < 2) {
        // A mode switch starts a fresh scanout. Keep its dimensions on every row.
        g_vdp2_regs[1] = geometry;
        std::swap(display_latched, change.display_was_enabled);
    }
}

static void compose_preview(Frame& picture) {
    int end = vdp2_lines();
    for (auto it = background_writes.rbegin(); it != background_writes.rend(); ++it) {
        if (it->rows < end) compose_rows(picture, it->rows, end);
        end = it->rows;
        exchange_background_write(*it);
    }
    compose_rows(picture, 0, end);
    for (auto& change : background_writes) exchange_background_write(change);
}

static void preview_scanout_state(State& s) {
    if (s.loading) background_writes.clear();
    if (s.loading && s.pos == s.data.size()) return;
    uint32_t count = uint32_t(background_writes.size());
    s(count);
    if (s.loading) {
        constexpr unsigned record_bytes = 13;
        if (count > (s.data.size() - s.pos) / record_bytes)
            state_fail("invalid ST-V background write count");
        background_writes.resize(count);
    }
    uint16_t last_row = 0;
    for (auto& change : background_writes) {
        uint8_t registers = change.registers, enabled = change.display_was_enabled;
        s(change.offset), s(change.previous), s(change.rows), s(change.width), s(registers), s(enabled);
        if (s.loading) {
            const size_t capacity = registers ? sizeof g_vdp2_regs : sizeof g_vdp2_vram;
            if (registers > 1 || enabled > 1 || change.rows < last_row || change.rows > 240 ||
                (change.width != 1 && change.width != 2 && change.width != 4) ||
                change.offset > capacity - change.width)
                state_fail("invalid ST-V background write");
            last_row = change.rows;
            change.registers = registers;
            change.display_was_enabled = enabled;
        }
    }
}
