// Display only: no writes into native framebuffer, memories, replay or score.
#include "point_display.h"
#include "point_awards.h"
#include "pickup_points.h"
#include <cstdio>

namespace terra_point_display {
struct Popup {
    AwardBox box;
    uint32_t value, start;
    uint8_t numerator, denominator;
};
static std::array<Popup, 24> popups;
static size_t popup_count;
struct LiveOffset {
    bool valid{};
    int x{}, y{}, offset_x{}, offset_y{};
};
static std::array<LiveOffset, terra_points::enemy_slots> live_offsets;
static uint64_t observed_serial, observed_epoch;
static uint32_t observed_tick;
static bool base_enabled, awarded_enabled, pickup_enabled;

static void load() {
    base_enabled = g_settings.flag("display", base_key);
    awarded_enabled = g_settings.flag("display", awarded_key);
    pickup_enabled = g_settings.flag("display", pickup_key);
    terra_points::configure(base_enabled, awarded_enabled);
    terra_pickup_points::configure(pickup_enabled);
    popup_count = 0;
    live_offsets.fill({});
}

static void choose(const char* key, bool value) {
    const auto previous = g_settings.get("display", key);
    g_settings.set("display", key, value ? "true" : "false");
    if (!host_settings_save()) {
        g_settings.set("display", key, previous);
        host_notify("Point Display could not be saved", "Check write access to the settings file.");
        return;
    }
    load();
}

static void draw(terra_native_overlay::Raster& raster, int width, int height, bool playing) {
    if (!base_enabled && !awarded_enabled && !pickup_enabled) return;
    if (observed_epoch != terra_points::epoch) {
        observed_epoch = terra_points::epoch;
        observed_serial = 0;
        popup_count = 0;
        live_offsets.fill({});
    }
    if (!playing || !terra_collision::combat(collision_layout) || width <= 0 || height <= 0) {
        popup_count = 0;
        live_offsets.fill({});
        if (awarded_enabled) terra_points::awards(collision_layout, [&](const auto& mark) {
            observed_serial = std::max(observed_serial, mark.serial);
        });
        return;
    }
    const uint32_t tick = ld32(collision_layout.tick);
    if (tick < observed_tick) {
        popup_count = 0;
        live_offsets.fill({});
    }
    observed_tick = tick;
    const auto first = popups.begin();
    popup_count = size_t(std::remove_if(first, first + popup_count, [&](const Popup& p) {
        return tick - p.start >= popup_ticks;
    }) - first);
    const int w = width / (width >= 640 ? 2 : 1), h = height / (height >= 384 ? 2 : 1);
    if (w <= 0 || h <= 0) return;
    const auto camera = terra_collision::read_vec(collision_layout.camera);
    auto project = [&](const auto& world, SDL_FPoint& p) {
        const auto depth = camera[2] - world[2];
        if (depth < 16 * terra_collision::unit) return false;
        const float f = 256.f / float(depth);
        p = {w / 2.f + float(world[0] - camera[0]) * f, h / 2.f + float(world[1] - camera[1]) * f};
        return p.x >= 0 && p.y >= 0 && p.x < w && p.y < h;
    };

    uint32_t palette[16];
    if (!vdp2_rank_palette(false, palette)) return; // Same native numeral tiles and palette as Rank.
    auto rect = [&](int x, int y, int right, int bottom, unsigned ink, float pulse, float opacity, AwardPalette hue, LabelKind kind) {
        const uint32_t rgb = palette[ink];
        const auto tinted = pulse >= 0 ? award_ink(rgb, pulse, hue) :
                            kind == LabelKind::enemy_base ? living_ink(rgb) :
                            kind == LabelKind::bomb ? bomb_ink(rgb) : InkRGB{((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f};
        raster.rect(x * width / w, y * height / h, right * width / w, bottom * height / h,
                    terra_native_overlay::Raster::color({tinted.r, tinted.g, tinted.b, opacity}));
    };
    // Match the native HUD atlas signature used by hud_text.inc before
    // caching auxiliary glyphs. Never read an unrelated scene's tile as a glyph.
    static std::array<std::array<uint8_t, 32>, auxiliary_count> original_auxiliary{};
    static bool has_auxiliary = false;
    if (!has_auxiliary) {
        const auto* first_char = g_vdp2_vram + 0x74000 + unsigned(' ') * 32;
        if (sh2_crc32(first_char, 95 * 32) == 0x17b62c08) {
            for (unsigned i = 0; i < original_auxiliary.size(); ++i)
                std::copy_n(g_vdp2_vram + 0x74000 + unsigned(auxiliary[i]) * 32, 32,
                            original_auxiliary[i].begin());
            has_auxiliary = true;
        }
    }
    auto label = [&](const SDL_FPoint& p, uint32_t value, LabelKind kind, unsigned num = 0, unsigned den = 0, float pulse = -1.f, float opacity = 1.f) {
        if (!has_visible_points(value)) return;
        const bool plus = kind == LabelKind::defeat;
        const AwardPalette hue = plus ? factor_palette(num, den) : AwardPalette::neutral;
        char text[28];
        const int bytes = point_label(text, sizeof text, value, kind, num, den);
        if (bytes <= 0 || bytes >= int(sizeof text)) return;
        const std::string_view content(text, std::size_t(bytes));
        const int bitmap_width = point_bitmap_edge(kind, point_columns(content) * 8);
        const int bitmap_height = point_bitmap_edge(kind, 8);
        if (bitmap_width > w || bitmap_height > h) return;
        int x = int(std::floor(p.x)) - bitmap_width / 2;
        int y = int(std::floor(p.y)) - (plus ? 4 : bitmap_height + 5);
        if (kind == LabelKind::bomb) { x = std::clamp(x, 0, w-bitmap_width); y = std::clamp(y, 0, h-bitmap_height); }
        if (y + bitmap_height <= 0) return;
        int col = 0;
        for (std::size_t offset = 0; offset < content.size(); ++col) {
            const unsigned ch = point_glyph(content, offset);
            if (ch == ' ') continue;
            const auto extra = std::size_t(std::find(auxiliary, auxiliary + auxiliary_count, ch) - auxiliary);
            const uint8_t* tile = nullptr;
            if (ch == times_glyph) {
                // Dedicated one-cell glyph; no lookup outside the known native atlas.
            } else if (extra == auxiliary_count) {
                if (ch < '0' || ch > '9') continue;
                tile = g_vdp2_vram + 0x74000 + unsigned(ch) * 32;
            } else if (has_auxiliary) {
                const auto& cached = original_auxiliary[extra];
                if (std::any_of(cached.begin(), cached.end(), [](auto v) { return v != 0; })) tile = cached.data();
            }
            for (int yy = 0; yy < 8; ++yy) {
                auto ink_at = [&](int xx) -> unsigned {
                    if (ch == times_glyph) return (times_mark[yy] & (0x80u >> xx)) ? 10 : 0;
                    if (!tile) return (fallback[extra][yy] & (0x80u >> xx)) ? 10 : 0;
                    return (tile[yy * 4 + xx / 2] >> ((xx & 1) ? 0 : 4)) & 15;
                };
                for (int xx = 0; xx < 8;) {
                    const unsigned ink = ink_at(xx);
                    int end = xx + 1;
                    while (end < 8 && ink_at(end) == ink) ++end;
                    if (ink) rect(x + point_bitmap_edge(kind, col*8 + xx), y + point_bitmap_edge(kind, yy),
                                  x + point_bitmap_edge(kind, col*8 + end), y + point_bitmap_edge(kind, yy+1),
                                  ink, pulse, opacity, hue, kind);
                    xx = end;
                }
            }
        }
    };

    if (base_enabled) {
        struct LiveLabel { AwardBox preferred; uint32_t points; unsigned slot; bool continuing; };
        std::array<LiveLabel, terra_points::enemy_slots> candidates;
        std::array<AwardBox, terra_points::enemy_slots> occupied;
        unsigned count = 0, placed = 0;
        terra_points::live_enemies(collision_layout, [&](const auto& mark) {
            SDL_FPoint p;
            if (!has_visible_points(mark.points) || !project(mark.world, p) || count == candidates.size()) return;
            const unsigned slot = (mark.owner - collision_layout.enemy_pool) / terra_points::actor_size;
            if (slot >= live_offsets.size()) return;
            char text[28];
            const int bytes = point_label(text, sizeof text, mark.points, LabelKind::enemy_base);
            if (bytes <= 0 || bytes >= int(sizeof text)) return;
            const int width = point_columns(std::string_view(text, std::size_t(bytes))) * 8;
            if (width > w || h < 8) return;
            const AwardBox wanted{std::clamp(int(p.x) - width / 2, 0, w - width),
                                  std::clamp(int(p.y) - 13, 0, h - 8), width, 8};
            const auto& previous = live_offsets[slot];
            const bool continuing = previous.valid && std::abs(previous.x - wanted.x) <= 40 &&
                                                     std::abs(previous.y - wanted.y) <= 40;
            candidates[count++] = {wanted, mark.points, slot, continuing};
        });
        std::sort(candidates.begin(), candidates.begin() + count, [](const LiveLabel& a, const LiveLabel& b) {
            if (a.continuing != b.continuing) return a.continuing;
            if (a.points != b.points) return a.points > b.points;
            return a.slot < b.slot;
        });
        std::array<LiveOffset, terra_points::enemy_slots> next{};
        for (unsigned i = 0; i < count; ++i) {
            const auto& current = candidates[i];
            const auto& previous = live_offsets[current.slot];
            const auto chosen = place_living_award(current.preferred, w, h, occupied.data(), placed,
                current.continuing ? previous.offset_x : 0, current.continuing ? previous.offset_y : 0);
            if (!chosen) continue;
            occupied[placed++] = *chosen;
            next[current.slot] = {true, current.preferred.x, current.preferred.y,
                                   chosen->x - current.preferred.x, chosen->y - current.preferred.y};
            const SDL_FPoint anchor{float(chosen->x) + chosen->w * .5f, float(chosen->y) + 13.f};
            label(anchor, current.points, LabelKind::enemy_base);
        }
        live_offsets = next;
    }
    if (pickup_enabled) {
        unsigned painted = 0;
        terra_pickup_points::visible(collision_layout, [&](const auto& mark) {
            SDL_FPoint p;
            if (painted < 48 && has_visible_points(mark.points) && project(mark.world, p)) {
                label(p, mark.points, LabelKind::bomb);
                ++painted;
            }
        });
    }
    if (awarded_enabled) {
        const uint64_t already_observed = observed_serial;
        terra_points::awards(collision_layout, [&](const auto& mark) {
            if (mark.serial <= already_observed) return;
            observed_serial = std::max(observed_serial, mark.serial);
            if (!has_visible_points(mark.points)) return; // Don't reserve space for a hidden label.
            SDL_FPoint p;
            if (tick - mark.tick >= popup_ticks || !project(mark.world, p)) return;
            if (popup_count == popups.size()) {
                std::move(popups.begin() + 1, popups.end(), popups.begin());
                --popup_count;
            }
            char text[28];
            const int bytes = point_label(text, sizeof text, mark.points, LabelKind::defeat,
                                          mark.multiplier_numerator, mark.multiplier_denominator);
            if (bytes <= 0 || bytes >= int(sizeof text)) return;
            const int length = point_columns(std::string_view(text, std::size_t(bytes)));
            std::array<AwardBox, popups.size()> occupied;
            for (size_t i = 0; i < popup_count; ++i) occupied[i] = popups[i].box;
            const AwardBox wanted{int(p.x) - length * 4, int(p.y) - 4, length * 8, 8};
            const AwardBox chosen = place_award(wanted, w, h, occupied.data(), popup_count);
            popups[popup_count++] = {chosen, mark.points, mark.tick, mark.multiplier_numerator, mark.multiplier_denominator};
        });
        for (size_t i = 0; i < popup_count; ++i) {
            const auto& popup = popups[i];
            const uint32_t age = tick - popup.start;
            const SDL_FPoint anchor{float(popup.box.x) + popup.box.w * .5f, float(popup.box.y) + 4.f};
            label(anchor, popup.value, LabelKind::defeat, popup.numerator, popup.denominator,
                  award_pulse(age), award_opacity(age));
        }
    }
}
} // namespace terra_point_display
