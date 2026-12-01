// Optional host overlay. The game loads its 8x8 text tiles and HUD palette from the disc.
#include <array>
#include <cstdio>

enum class RankDisplay { Off, Number, Graph, Both };
static const char* const rank_values[] = {"off", "number", "graph", "both"};
static const char* const rank_names[] = {"Off", "Number", "Graph", "Both"};
static RankDisplay rank_display;
static Frame* rank_source;
static constexpr int rank_width = 104, rank_height = 8;
static std::array<uint32_t, rank_width * rank_height * 4> rank_underlay;
static bool rank_painted;

struct RankHistory {
    const SH2Module* stage = nullptr;
    uint32_t tick = 0;
    uint8_t current = 0;
    bool visible = false;
    std::array<uint8_t, 60> past{};
    unsigned next = 0, count = 0;
    uint64_t fraction_ns = 0;

    void append(uint8_t value) {
        past[next] = value;
        next = (next + 1) % past.size();
        count = std::min(count + 1, unsigned(past.size()));
    }

    void observe(const SH2Module* combat, uint32_t update, uint8_t value, uint64_t field_ns) {
        if (!combat) {
            *this = {};
            return;
        }
        visible = update != 0;
        if (!visible) return;
        if ((combat == stage && update < tick) ||
            (combat != stage && (std::strcmp(combat->name, "STG_B") == 0 ||
                                 std::strcmp(combat->name, "ARCADE_1") == 0))) {
            *this = {};
            visible = true;
        }
        if (!count) append(value);
        if (combat == stage && update > tick) {
            const uint64_t elapsed = uint64_t(update - tick) * field_ns;
            fraction_ns += elapsed;
            const unsigned seconds = unsigned(std::min<uint64_t>(fraction_ns / 1000000000, past.size()));
            fraction_ns %= 1000000000;
            for (unsigned i = 0; i < seconds; ++i) append(i + 1 == seconds ? value : current);
        }
        stage = combat;
        tick = update;
        current = value;
    }

    uint8_t ago(unsigned seconds) const {
        return past[(next + past.size() - 1 - seconds) % past.size()];
    }
};
static RankHistory rank_history;

#ifdef TERRA_STV
static constexpr uint32_t rank_scene = 0x0608da80, rank_tick = 0x060bd9a8, rank_value = 0x0608dba4;
#else
static constexpr uint32_t rank_scene = 0x0608ffb8, rank_tick = 0x060c552c, rank_value = 0x06090120;
#endif

static void observe_rank() {
    if (rank_display == RankDisplay::Off) return;
    const SH2Module* combat = nullptr;
    for (int i = 0; i < sh2_active_slots(); ++i) {
        const auto* m = sh2_active_slot(i);
        if (m && m->base == 0x060e0000 && std::strcmp(m->name, "STG_E") != 0) {
            combat = m;
            break;
        }
    }
    // Both games retain the stage and its counter after a credit ends.
    const unsigned scene = ld8(rank_scene);
    bool playing = scene == 6;
#ifndef TERRA_STV
    playing |= scene == 7; // Saturn training also uses the combat dispatcher.
#endif
    rank_history.observe(playing ? combat : nullptr, ld32(rank_tick), uint8_t(ld32(rank_value)), video_frame_ns());
}

bool vdp2_rank_palette(bool game_over_fade, uint32_t (&palette)[16]);

static void paint_rank(Frame& input) {
    if (input.w < 256 || input.h < 192) return;
    const int sx = input.w >= 640 ? 2 : 1, sy = input.h >= 384 ? 2 : 1;
    const int left = std::max(4, (input.w / sx - 304) / 2);
    const int top = input.h / sy - 16;  // Same baseline as CREDITS.
    const int pitch = rank_width * sx;
    const int origin = top * sy * input.w + left * sx;
    // Dispatcher phase 2 includes play and the continue countdown. Phase 6
    // fades that playfield out, then phases 7 and 8 show the GAME OVER art.
    const unsigned game_phase = ld8(rank_scene + 1);
    uint32_t palette[16];
    const bool showing = rank_display != RankDisplay::Off && rank_history.visible &&
                         (game_phase == 2 || game_phase == 6) && vdp2_rank_palette(game_phase == 6, palette);
    // Keep just the pixels behind the HUD for a live menu toggle on a paused field.
    // A new field arrives already composed; it needs no restoration.
    for (int y = 0; y < rank_height * sy; ++y) {
        uint32_t* pixels = input.px.data() + origin + y * input.w;
        uint32_t* saved = rank_underlay.data() + y * pitch;
        if (rank_painted) std::copy_n(saved, pitch, pixels);
        else if (showing) std::copy_n(pixels, pitch, saved);
    }
    rank_painted = showing;
    if (!showing) return;
    auto dot = [&](int x, int y, unsigned ink) {
        const int at = (top + y) * sy * input.w + (left + x) * sx;
        for (int row = 0; row < sy; ++row)
            std::fill_n(input.px.data() + at + row * input.w, sx, palette[ink]);
    };
    const bool number = rank_display != RankDisplay::Graph;
    if (number) {
        char label[9];
        std::snprintf(label, sizeof label, "RANK %u", unsigned(rank_history.current));
        for (int i = 0; label[i]; ++i) {
            const auto* tile = g_vdp2_vram + 0x74000 + unsigned(label[i]) * 32;
            for (int y = 0; y < 8; ++y) {
                for (int x = 0; x < 8; ++x) {
                    const unsigned packed = tile[y * 4 + x / 2];
                    const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
                    if (ink) dot(i * 8 + x, y, ink);
                }
            }
        }
    }
    if (rank_display == RankDisplay::Number) return;

    // One minute of gameplay, with the newest value at the right edge. Quantizing
    // the vertical bounds keeps small rank changes legible without a labelled axis.
    const int x0 = number ? 65 : 0, width = 39;
    int low = rank_history.current, high = low;
    for (unsigned i = 0; i < rank_history.count; ++i) {
        const int value = rank_history.ago(i);
        low = std::min(low, value);
        high = std::max(high, value);
    }
    low = (low / 16) * 16;
    high = std::max(low + 16, (high + 15) / 16 * 16);
    auto y_for = [&](int value) { return 6 - ((value - low) * 6 + (high - low) / 2) / (high - low); };
    const double phase = rank_history.fraction_ns / 1.0e9;
    int last_x = x0 + width - 1, last_y = y_for(rank_history.current);
    dot(last_x, last_y + 1, 3);
    dot(last_x, last_y, 13);
    for (unsigned i = 0; i < rank_history.count; ++i) {
        const int x = x0 + width - 1 - int((i + phase) * (width - 1) / 60.0 + 0.5);
        const int y = y_for(rank_history.ago(i));
        // A stepped line follows the discrete difficulty values.
        for (int col = x; col < last_x; ++col) {
            dot(col, y + 1, 3);
            dot(col, y, 10);
        }
        for (int row = std::min(y, last_y); row <= std::max(y, last_y); ++row)
            dot(last_x, row, 10);
        last_x = x;
        last_y = y;
    }
}

// Called on the software scanout after the raw movie and QA capture, before SDL presents it.
void terra_rank_field(Frame& picture) {
    rank_source = &picture;
    rank_painted = false;
    if (rank_display == RankDisplay::Off) return;
    observe_rank();
    paint_rank(picture);
}

static void load_rank_display() {
    const auto value = g_settings.get("display", "rank_hud");
    const auto it = std::find(std::begin(rank_values), std::end(rank_values), value);
    rank_display = it == std::end(rank_values) ? RankDisplay::Off : RankDisplay(it - std::begin(rank_values));
}

static void set_rank_display(int choice) {
    rank_display = RankDisplay(choice);
    if (rank_display == RankDisplay::Off) rank_history = {};
    else observe_rank();
    if (rank_source) {
        paint_rank(*rank_source);
        g_last = rank_source;
        crt_dirty = true;
        if (!active_crt && g_tex && g_tex_w == g_last->w && g_tex_h == g_last->h)
            SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
    }
    g_settings.set("display", "rank_hud", rank_values[choice]);
    host_settings_save();
}
