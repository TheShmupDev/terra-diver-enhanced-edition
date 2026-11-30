// Terra Diver's mist and stage transitions use VDP2 rotation screen 0,
// parameter A, with a bitmap in VRAM. Keep coordinates in the chip's
// fixed-point formats, including the truncation between matrix and scale.
struct RotationAxis {
    int32_t matrix[3]{};
    int32_t center = 0, scale = 0, delta = 0;
};

struct RotationBitmap {
    Nbg texture{};
    RotationAxis axes[2]{};
    int32_t origin[3]{}, row_step[2]{};
    int overflow = 0;
};

static bool rotation_bitmap_mode() {
    return (reg(0x2A) & 0x0200) && !(reg(0xB0) & 3) && !(reg(0xB4) & 1);
}

static RotationBitmap rotation_bitmap() {
    RotationBitmap r;
    Nbg& s = r.texture;
    if (!(reg(0x20) & 0x10) || !rotation_bitmap_mode()) return r;
    s.on = true;
    s.prio = reg(0xFC) & 7;
    s.opaque = reg(0x20) & 0x1000;
    s.colors = reg(0x2A) >> 12 & 7;
    s.bm_w = 512;
    s.bm_h = reg(0x2A) & 0x0400 ? 512 : 256;
    s.bm_addr = (reg(0x3E) & 7) * 0x20000;
    s.bm_pal = (reg(0x2E) & 7) << 4;
    s.bm_spr = reg(0x2E) & 0x20;
    s.bm_scc = reg(0x2E) & 0x10;
    s.caos = (reg(0xE6) & 7) << 8;
    s.cc = reg(0xEC) & 0x10;
    s.ratio = reg(0x10C) & 31;
    s.offset = reg(0x110) & 0x10;
    s.offset_b = reg(0x112) & 0x10;
    r.overflow = reg(0x3A) >> 10 & 3;

    const uint32_t table = (((reg(0xBC) & 7u) << 16 | reg(0xBE)) & ~0x41u) * 2;
    auto fixed = [&](int offset, int bits, int shift = 6) {
        uint32_t value = uint32_t(vw(table + offset)) << 16 | vw(table + offset + 2);
        return signed_bits(value >> shift, bits);
    };
    int pivot[3], center[3];
    for (int i = 0; i < 3; ++i) {
        pivot[i] = signed_bits(vw(table + 52 + i * 2), 14);
        center[i] = signed_bits(vw(table + 60 + i * 2), 14);
        r.origin[i] = fixed(i * 4, 23) - pivot[i] * 1024;
    }
    for (int i = 0; i < 2; ++i) {
        r.row_step[i] = reg(0xB2) & (1 << i) ? 0 : fixed(12 + i * 4, 13);
        RotationAxis& axis = r.axes[i];
        axis.center = center[i] * 1024 + fixed(68 + i * 4, 24);
        for (int j = 0; j < 3; ++j) {
            axis.matrix[j] = fixed(28 + (i * 3 + j) * 4, 14);
            axis.center += axis.matrix[j] * (pivot[j] - center[j]);
        }
        axis.delta = (axis.matrix[0] * fixed(20, 13) + axis.matrix[1] * fixed(24, 13)) >> 10;
        axis.scale = fixed(76 + i * 4, 24, 0);
    }
    return r;
}

struct RotationLine {
    int64_t start[2]{}, step[2]{};
};

static RotationLine rotation_line(const RotationBitmap& r, int y) {
    RotationLine line;
    if (!r.texture.on) return line;
    for (int i = 0; i < 2; ++i) {
        const RotationAxis& axis = r.axes[i];
        int64_t source = int64_t(axis.matrix[0]) * (r.origin[0] + y * r.row_step[0])
                       + int64_t(axis.matrix[1]) * (r.origin[1] + y * r.row_step[1])
                       + int64_t(axis.matrix[2]) * r.origin[2];
        line.start[i] = int64_t(axis.center) * 65536 + (source >> 10) * axis.scale;
        line.step[i] = int64_t(axis.delta) * axis.scale;
    }
    return line;
}

static bool rotation_pixel(const RotationBitmap& r, const RotationLine& line, int x, Pix& p) {
    const Nbg& s = r.texture;
    int sx = int((line.start[0] + x * line.step[0]) >> 26);
    int sy = int((line.start[1] + x * line.step[1]) >> 26);
    if (r.overflow == 3 && (unsigned(sx) >= 512 || unsigned(sy) >= 512)) return false;
    if (r.overflow == 2 && (unsigned(sx) >= unsigned(s.bm_w) || unsigned(sy) >= unsigned(s.bm_h))) return false;
    p.spr = s.bm_spr;
    p.scc = s.bm_scc;
    return dot(s, s.bm_addr, sx & (s.bm_w - 1), sy & (s.bm_h - 1), s.bm_w, s.bm_pal, p);
}
