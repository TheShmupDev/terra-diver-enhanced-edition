#include "native_hud_mask.h"
// Optional host overlay. The game loads its 8x8 text tiles and HUD palette from the disc.
#include "rank_location.h"
#include "hud_slots.h"
#include "fps_counter.h"
#include <array>
#include <cstdio>

using RankDisplay = terra_rank::Display;
static constexpr auto& rank_names = terra_rank::display_names;
static RankDisplay rank_display = terra_rank::default_display;
static auto rank_units = terra_rank::default_units;
static terra_rank::Location rank_location = terra_rank::BottomLeft;
static terra_extend::Position next_extend_position = terra_extend::Position::Off;
static terra_fps::Position fps_position = terra_fps::Position::Off;
static auto visible_fps() { return terra_fps::visible(fps_position, rank_display, rank_location, next_extend_position); }
static bool fps_conflict() { return fps_position != visible_fps(); }
static bool fps_blocks_rank(RankDisplay chosen, terra_rank::Location at) {
    return terra_extend::slot_blocked(visible_fps(), chosen, at);
}
static bool fps_blocks_extend(terra_extend::Position chosen) {
    return chosen != terra_extend::Position::Off && chosen == visible_fps();
}
static bool extend_conflict() { return terra_extend::slot_blocked(next_extend_position, rank_display, rank_location); }
static Frame* rank_source;
static constexpr int rank_width = 104, rank_height = 8;
static std::array<uint32_t, rank_width * rank_height * 4> rank_underlay;
static int rank_saved_origin, rank_saved_pitch;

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

static void restore_next_extend(Frame& picture);
static void paint_next_extend(Frame& picture);

static void paint_rank(Frame& input) {
    if (input.w < 256 || input.h < 192) return;
    const int sx = input.w >= 640 ? 2 : 1, sy = input.h >= 384 ? 2 : 1;
    // A paused field still contains the previous overlay, possibly at another position.
    if (rank_saved_pitch) {
        for (int y = 0; y < rank_height * sy; ++y)
            std::copy_n(rank_underlay.data() + y * rank_saved_pitch, rank_saved_pitch,
                        input.px.data() + rank_saved_origin + y * input.w);
        rank_saved_pitch = 0;
    }
    // Dispatcher phase 2 includes play and the continue countdown. Phase 6
    // fades that playfield out, then phases 7 and 8 show the GAME OVER art.
    const unsigned game_phase = ld8(rank_scene + 1);
    uint32_t palette[16];
    const bool showing = rank_display != RankDisplay::Off && rank_history.visible &&
                         (game_phase == 2 || game_phase == 6) && vdp2_rank_palette(game_phase == 6, palette);
    if (!showing) return;

    char label[9];
    // Both unit choices fit the same eight native tiles: "RANK 255"/"RANK 100".
    const auto displayed = terra_rank::displayed_rank(rank_history.current, rank_units);
    const int label_width = 8 * std::snprintf(label, sizeof label, "RANK %u", displayed);
    constexpr int graph_width = 39;
    const int content = rank_display == RankDisplay::Both ? rank_width :
                        rank_display == RankDisplay::Number ? label_width : graph_width;
    const int field_width = input.w / sx;
    const int margin = terra_hud::side_margin(field_width);
    const bool centered = rank_location == terra_rank::TopCenter;
    const int left = centered ? (field_width - content) / 2 :
                     rank_location == terra_rank::BottomRight ? field_width - margin - content : margin;
    const int top = centered ? terra_hud::top_safe_row : input.h / sy - terra_hud::footer_reserve;
    rank_saved_origin = top * sy * input.w + left * sx;
    rank_saved_pitch = content * sx;
    for (int y = 0; y < rank_height * sy; ++y)
        std::copy_n(input.px.data() + rank_saved_origin + y * input.w, rank_saved_pitch,
                    rank_underlay.data() + y * rank_saved_pitch);
    auto dot = [&](int x, int y, unsigned ink) {
        const int at = (top + y) * sy * input.w + (left + x) * sx;
        for (int row = 0; row < sy; ++row) {
            std::fill_n(input.px.data() + at + row * input.w, sx, palette[ink]);
            if (auto* cover = terra_native_hud::mask(input.w, input.h))
                std::fill_n(cover + at + row * input.w, sx, uint8_t{1});
        }
    };
    const bool number = rank_display != RankDisplay::Graph;
    if (number) {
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
    const int x0 = number ? 65 : 0, width = graph_width;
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
    rank_saved_pitch = 0;
    if (rank_display == RankDisplay::Off) return;
    observe_rank();
    paint_rank(picture);
}

static void load_rank_display() {
    fps_position = terra_fps::configured(g_settings.get("display", terra_fps::key));
    rank_units = terra_rank::units_from_setting(g_settings.get("display", terra_rank::units_key));
    rank_location = terra_rank::from_setting(g_settings.get("display", "rank_hud_location"));
    rank_display = terra_rank::display_from_setting(g_settings.get("display", "rank_hud"));
    next_extend_position = terra_extend::position_from_setting(
        g_settings.get("display", terra_extend::position_key), g_settings.flag("display", "next_extend"),
        rank_display, rank_location);
}

static void refresh_rank() {
    if (rank_source) {
        restore_next_extend(*rank_source);
        paint_rank(*rank_source);
        paint_next_extend(*rank_source);
        g_last = rank_source;
        crt_dirty = true;
        if (!active_crt && g_tex && g_tex_w == g_last->w && g_tex_h == g_last->h)
            SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
    }
}

static void notify_extend_conflict() {
    host_notify("HUD position in use", "Move Next extend or choose a different position.");
}

static void notify_fps_conflict() {
    host_notify("HUD position in use", "Move the FPS counter or choose a different position.");
}

static void set_fps_position(int choice) {
    const auto chosen = terra_fps::Position(choice);
    if (terra_fps::occupied(chosen, rank_display, rank_location, next_extend_position)) {
        host_notify("HUD position in use", "Move Rank or Next Extend, or choose a different position.");
        return;
    }
    if (chosen == fps_position) return;
    const auto previous = g_settings.get("display", terra_fps::key);
    g_settings.set("display", terra_fps::key, terra_fps::values[choice]);
    if (!host_settings_save()) {
        g_settings.set("display", terra_fps::key, previous);
        host_notify("FPS position could not be saved", "Check write access to the settings file.");
        return;
    }
    fps_position = chosen;
}

static void set_rank_display(int choice) {
    const auto chosen = RankDisplay(choice), previous = rank_display;
    if (chosen == previous) return;
    if (previous == RankDisplay::Off && fps_blocks_rank(chosen, rank_location)) {
        notify_fps_conflict();
        return;
    }
    if (previous == RankDisplay::Off && terra_extend::slot_blocked(next_extend_position, chosen, rank_location)) {
        notify_extend_conflict();
        return;
    }
    g_settings.set("display", "rank_hud", terra_rank::displays[choice]);
    if (!host_settings_save()) {
        g_settings.set("display", "rank_hud", terra_rank::displays[int(previous)]);
        host_notify("Rank HUD could not be saved", "Check write access to the settings file.");
        return;
    }
    rank_display = chosen;
    if (rank_display == RankDisplay::Off) rank_history = {};
    else observe_rank();
    refresh_rank();
}

static void set_rank_units(int choice) {
    const auto previous = rank_units;
    rank_units = terra_rank::Units(choice);
    g_settings.set("display", terra_rank::units_key, terra_rank::units_values[choice]);
    if (!host_settings_save()) {
        rank_units = previous;
        g_settings.set("display", terra_rank::units_key, terra_rank::units_values[int(previous)]);
        host_notify("Rank units could not be saved", "Check write access to the settings file.");
        return;
    }
    refresh_rank();
}

static void set_rank_location(int choice) {
    const auto previous = rank_location, chosen = terra_rank::Location(choice);
    if (chosen == previous) return;
    if (fps_blocks_rank(rank_display, chosen)) {
        notify_fps_conflict();
        return;
    }
    if (terra_extend::slot_blocked(next_extend_position, rank_display, chosen)) {
        notify_extend_conflict();
        return;
    }
    rank_location = chosen;
    g_settings.set("display", "rank_hud_location", terra_rank::locations[choice]);
    if (!host_settings_save()) {
        rank_location = previous;
        g_settings.set("display", "rank_hud_location", terra_rank::locations[previous]);
        host_notify("Rank HUD location could not be saved", "Check write access to the settings file.");
        return;
    }
    refresh_rank();
}

static void set_next_extend_location(int choice) {
    using terra_extend::Position;
    const auto chosen = Position(choice);
    if (fps_blocks_extend(chosen)) {
        notify_fps_conflict();
        return;
    }
    if (terra_extend::slot_blocked(chosen, rank_display, rank_location)) {
        host_notify("HUD position in use", terra_extend::conflict_help);
        return;
    }
    const auto previous = g_settings.get("display", terra_extend::position_key);
    if (chosen == next_extend_position && previous == terra_extend::position_values[choice]) return;
    const auto old_bool = g_settings.get("display", "next_extend");
    g_settings.set("display", terra_extend::position_key, terra_extend::position_values[choice]);
    // Preserve a useful value for old versions when downgrading the game.
    g_settings.set("display", "next_extend", chosen == Position::Off ? "false" : "true");
    if (!host_settings_save()) {
        g_settings.set("display", terra_extend::position_key, previous);
        g_settings.set("display", "next_extend", old_bool);
        host_notify("Next Extend position could not be saved", "Check write access to the settings file.");
        return;
    }
    next_extend_position = chosen;
    refresh_rank();
}

#include "next_extend.inc"
