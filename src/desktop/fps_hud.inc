// Host-only instrumentation. The native combat counters advance on game
// updates, not video fields. Presenting or skipping a picture cannot count.
static terra_fps::Sample fps_rate;

static void sample_fps(bool playing, uint64_t emulated_ns) {
    if (visible_fps() == terra_fps::Position::Off || !playing || !terra_collision::combat(collision_layout)) {
        fps_rate.reset();
        return;
    }
    const auto paced_at = Clock::now();
    const auto wall_ns = SDL_GetTicksNS();
    fps_rate.observe(true, ld32(collision_layout.tick), wall_ns);
    const auto flags = SDL_GetWindowFlags(g_win);
    fps_rate.warning.observe(g_paced && (flags & SDL_WINDOW_INPUT_FOCUS) &&
        !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)) &&
        terra_replay::mode != terra_replay::Mode::Play, g_base + std::chrono::nanoseconds(emulated_ns), paced_at);
}

static void draw_fps(terra_native_overlay::Raster& raster, int width, int height, bool playing) {
    const auto position = visible_fps();
    if (position == terra_fps::Position::Off || !playing || !fps_rate.ready ||
        !terra_collision::combat(collision_layout)) return;
    const int w = width / (width >= 640 ? 2 : 1), h = height / (height >= 384 ? 2 : 1);
    if (w < 256 || h < 192) return;
    uint32_t palette[16];
    if (!vdp2_rank_palette(false, palette)) return;
    char text[18];
    const int length = std::snprintf(text, sizeof text, "FPS %u", fps_rate.rate);
    if (length <= 0 || size_t(length) >= sizeof text) return;
    const auto [left, top] = terra_hud::extend_origin(position, w, h, length * 8,
        hud_layout().center_width(terra_hud::Position::BottomCenter), hud_layout().center_width(terra_hud::Position::TopCenter));
    if (left < 0 || top < 0 || left + length * 8 > w || top + 8 > h) return;
    const bool red = fps_rate.warning.on_draw(Clock::now());
    for (int i = 0; i < length; ++i) {
        const auto* tile = g_vdp2_vram + 0x74000 + unsigned(text[i]) * 32;
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            const unsigned packed = tile[y * 4 + x / 2];
            const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
            if (!ink) continue;
            const int xx = left + i * 8 + x, yy = top + y;
            auto rgb = palette[ink];
            if (red) {
                const unsigned level = std::max({(rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u});
                rgb = (level << 16) | ((level / 4) << 8) | (level / 4);
            }
            raster.rect(xx * width / w, yy * height / h, (xx+1) * width / w, (yy+1) * height / h,
                        {Uint8(rgb >> 16), Uint8(rgb >> 8), Uint8(rgb), 255});
        }
    }
}
