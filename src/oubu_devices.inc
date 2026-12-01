// The in-credit DEVICESELECT display uses the HUD's 8x8 character map.
// Fit the four icons beside the original countdown and reuse its blinking tile.
static int device_pixel(const Nbg& s, int x, int y, Pix& pixel) {
    const unsigned player = x >= 176;
    const int origin = player ? 240 : 16;
    const int dx = x - origin;
    if (dx < 0 || dx >= 104 || y < 8 || y >= 32) return -1;
    auto tile = [&](int column, int row) {
        return vw(s.plane[0] + 2 * (row * 64 + origin / 8 + column));
    };
    auto draw = [&](uint16_t name, int px, int py) {
        const unsigned chr = (name & 0xfff) | ((s.supp & 0x1c) << 10);
        const unsigned pal = (name >> 12) | ((s.supp >> 1) & 0x70);
        return int(dot(s, chr * 32, px & 7, py & 7, 8, pal, pixel));
    };
    if (y >= 24) {
        if (!roster::pilot(player) || dx >= 64 || tile(1, 3) != 0xca53 ||
            tile(2, 3) != 0xca48 || tile(3, 3) != 0xca49) return -1;
        return draw(0xca00 | "  OU-BU "[dx / 8], dx, y);
    }
    if (!roster::enabled || dx < 32 || tile(0, 0) != 0xca44 || tile(1, 0) != 0xca45)
        return -1;
    const unsigned slot = (dx - 32) / 18, px = (dx - 32) % 18, py = y - 8;
    if (px >= 16) return 0;
    const unsigned cell = (py / 8) * 2 + px / 8;
    if (slot < 3) {
        const uint16_t name = slot == 1 && roster::pilot(player) ? uint16_t(0xdb19 + cell) :
                              tile(4 + 3 * slot + px / 8, 1 + py / 8);
        return draw(name, px, py);
    }
    if (roster::pilot(player) && tile(7, 1) != 0xdb19) return 0;
    const unsigned index = roster::frames[(py * 2 + 3) * 40 + px * 2 + 4];
    if (!index) return 0;
    pixel.rgb = rgb555(roster::sprite_colour(roster::flight_ink | index));
    pixel.msb = true;
    return 1;
}
