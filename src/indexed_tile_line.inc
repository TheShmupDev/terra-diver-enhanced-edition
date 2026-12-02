// Each scanline worker decodes its current row directly from VRAM. Entry
// zero is transparent. The presence bit preserves opaque palette entry zero.
constexpr uint16_t tile_present = 0x8000, tile_priority = 0x4000, tile_colour = 0x2000;
constexpr uint16_t tile_index_mask = 0x1fff;
static const uint16_t* indexed_tile_line(const Nbg& s, int width, int y, uint16_t* pixels) {
    const uint32_t sx = uint32_t(s.sx) >> 8;
    const uint32_t sy = uint32_t(s.sy + y * s.dy) >> 8;
    const int first = sx & 7;
    // Decode whole cells, including the unused dots at the left and right edges.
    // This also keeps horizontally flipped rows contiguous in the output.
    for (int x = 0; x < first + width; x += 8) {
        Nbg::TileRow tile;
        decode_tile_row(s, (sx & ~7u) + x, sy, tile);
        const uint16_t flags = tile_present | (tile.special_priority ? tile_priority : 0) |
                               (tile.special_colour ? tile_colour : 0);
        if (s.colors == 0) {
            const uint32_t address = tile.base + tile.row * 4;
            const uint32_t inks = (uint32_t(vw(address)) << 16) | vw(address + 2);
            const uint16_t palette = uint16_t(s.caos + tile.palette * 16) | flags;
            for (int i = 0; i < 8; ++i) {
                const unsigned ink = (inks >> (4 * (7 - (i ^ tile.flip_x)))) & 15;
                pixels[x + i] = ink || s.opaque ? uint16_t(palette + ink) : 0;
            }
        } else {
            const uint32_t address = tile.base + tile.row * 8;
            const uint16_t palette = uint16_t(s.caos + (tile.palette & 0x70) * 16) | flags;
            for (int i = 0; i < 8; ++i) {
                const unsigned ink = vb(address + (i ^ tile.flip_x));
                pixels[x + i] = ink || s.opaque ? uint16_t(palette + ink) : 0;
            }
        }
    }
    return pixels + first;
}
