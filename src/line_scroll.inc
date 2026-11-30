// Each NBG0/1 line table entry packs the enabled X, Y and X zoom fields
// in that order. A Y entry resets the normal vertical scroll accumulator.
static void set_line_scroll(Nbg& screen, const Nbg& base, int n, int y, unsigned control) {
    if (!base.on || !(control & 14)) return;
    const unsigned group = 1u << ((control >> 4) & 3);
    const unsigned fields = unsigned(bool(control & 2)) + unsigned(bool(control & 4)) + unsigned(bool(control & 8));
    const unsigned index = unsigned(y) / group;
    uint32_t table = ((uint32_t(reg(0xA0 + 4 * n) & 7) << 16) | (reg(0xA2 + 4 * n) & 0xFFFE)) * 2;
    table += index * fields * 4;
    auto next = [&](int mask) {
        const int value = ((vw(table) & mask) << 8) | (vw(table + 2) >> 8);
        table += 4;
        return value;
    };
    if (control & 2) screen.sx = base.sx + next(0x7FF);
    if (control & 4) screen.sy = base.sy + next(0x7FF) - int(index * group) * base.dy;
    if (control & 8) screen.dx = next(7);
}
