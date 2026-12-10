// Host-only instrumentation. The native combat counters advance on game
// updates, not video fields. Presenting or skipping a picture cannot count.
static terra_fps::Sample fps_rate;

static void sample_fps(bool playing) {
    if (visible_fps() == terra_fps::Position::Off || !playing || !terra_collision::combat(collision_layout)) {
        fps_rate.reset();
        return;
    }
    fps_rate.observe(true, ld32(collision_layout.tick), SDL_GetTicksNS());
}

static void draw_fps(const SDL_FRect& dst, bool playing) {
    const auto position = visible_fps();
    if (position == terra_fps::Position::Off || !playing || !fps_rate.ready ||
        !terra_collision::combat(collision_layout)) return;
    const int w = g_tex_w / (g_tex_w >= 640 ? 2 : 1), h = g_tex_h / (g_tex_h >= 384 ? 2 : 1);
    if (w < 256 || h < 192) return;
    uint32_t palette[16];
    if (!vdp2_rank_palette(false, palette)) return;
    char text[18];
    const int length = std::snprintf(text, sizeof text, "FPS %u", fps_rate.rate);
    if (length <= 0 || size_t(length) >= sizeof text) return;
    const auto [left, top] = terra_hud::extend_origin(position, w, h, length * 8);
    if (left < 0 || top < 0 || left + length * 8 > w || top + 8 > h) return;
    const float sx = dst.w / w, sy = dst.h / h;
    if (sx <= 0 || sy <= 0) return;
    // Use the same native HUD font and palette as Rank and Next Extend.
    // Fixed upper bounds, one geometry batch, no texture upload or readback.
    constexpr int max_pixels = 17 * 64;
    static std::array<SDL_Vertex, max_pixels * 4> vertices;
    static std::array<int, max_pixels * 6> indices;
    int count = 0;
    for (int i = 0; i < length; ++i) {
        const auto* tile = g_vdp2_vram + 0x74000 + unsigned(text[i]) * 32;
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            const unsigned packed = tile[y * 4 + x / 2];
            const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
            if (!ink) continue;
            const float xx = dst.x + (left + i * 8 + x) * sx, yy = dst.y + (top + y) * sy;
            const auto rgb = palette[ink];
            const SDL_FColor color{float((rgb >> 16) & 255) / 255.f, float((rgb >> 8) & 255) / 255.f, float(rgb & 255) / 255.f, 1};
            const int v = count * 4, t = count * 6;
            vertices[v] = {{xx, yy}, color, {}};
            vertices[v+1] = {{xx + sx, yy}, color, {}};
            vertices[v+2] = {{xx + sx, yy + sy}, color, {}};
            vertices[v+3] = {{xx, yy + sy}, color, {}};
            indices[t] = v; indices[t+1] = v+1; indices[t+2] = v+2;
            indices[t+3] = v; indices[t+4] = v+2; indices[t+5] = v+3;
            ++count;
        }
    }
    if (count) SDL_RenderGeometry(g_ren, nullptr, vertices.data(), count*4, indices.data(), count*6);
}
