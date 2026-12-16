// Display only: no writes into native framebuffer, memories, replay or score.
#include "point_display.h"
#include "point_awards.h"
#include "pickup_points.h"
#include "hud_text.inc"
#include "menu_tiles.h"
#include <cstdio>

namespace terra_point_display {
struct Popup {
    AwardBox box;
    uint32_t value, start;
    uint8_t numerator, denominator;
};
static std::array<Popup, popup_capacity> popups;
static size_t popup_count;
struct LiveOffset {
    bool valid{};
    int x{}, y{}, offset_x{}, offset_y{};
};
static std::array<LiveOffset, terra_boss::max_slots> live_offsets;
static uint64_t observed_serial, observed_epoch;
static uint32_t observed_tick;
static bool lock_points_enabled, base_enabled, awarded_enabled, pickup_enabled, health_enabled, enemy_health_enabled;

static bool enabled() {
    return lock_points_enabled || base_enabled || awarded_enabled || pickup_enabled || health_enabled || enemy_health_enabled;
}

static void load() {
    lock_points_enabled = g_settings.flag("display", lock_points_key);
    health_enabled = g_settings.flag("display", health_key);
    enemy_health_enabled = g_settings.flag("display", enemy_health_key);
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
        host_notify("HUD setting could not be saved", "Check write access to the settings file.");
        return;
    }
    load();
}

static void draw_lock_point(terra_native_overlay::Raster& raster, int x, int y, int sx, int sy) {
    // A hollow mint diamond sits inside the stock red/orange circular crosshair.
    constexpr SDL_Color rim{21, 56, 46, 255}, mint{139, 255, 191, 255};
    for (int dy = -4; dy <= 4; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            const int radius = std::abs(dx) + std::abs(dy);
            if (radius < 2 || radius > 4) continue;
            raster.rect((x + dx) * sx, (y + dy) * sy, (x + dx + 1) * sx, (y + dy + 1) * sy,
                        radius == 3 ? mint : rim);
        }
    }
}

static int meter_width(terra_boss::Health health) {
    return health.main ? 44 : health.current ? 18 : 0;
}

static int meter_height(terra_boss::Health health) {
    return health.main ? 6 : health.current ? 4 : 0;
}

static void draw_meter(terra_native_overlay::Raster& raster, int sx, int sy, AwardBox box,
                       int text_width, terra_boss::Health health) {
    auto fill = [&](int x, int y, int w, int h, uint32_t rgb) {
        raster.rect(x*sx, y*sy, (x+w)*sx, (y+h)*sy, {Uint8(rgb>>16), Uint8(rgb>>8), Uint8(rgb), 255});
    };
    const int center = box.x + box.w / 2;
    const auto& blue = score_notice::hud_ink;
    const auto& gold = score_notice::warm;
    if (health.main) {
        if (const auto* font = hud_text::original_font()) {
            int left = center - text_width / 2;
            // Keep the gold glyphs legible through explosions.
            fill(left - 1, box.y, text_width + 2, 8, blue[2]);
            for (char ch : std::string_view("BOSS")) {
                menu_tiles::draw_tile(font->data() + (ch - ' ') * 32, 8, true, [&](int x, int y, uint32_t rgb) {
                    fill(left + x, box.y + y, 1, 1, rgb);
                });
                left += 8;
            }
        }
    }
    const int w = meter_width(health), h = meter_height(health);
    const int x = center - w / 2, y = box.y + box.h - h;
    const int filled = std::max(1, (w - 2) * health.current / health.maximum);
    fill(x, y, w, h, blue[1]);
    fill(x+1, y+1, w-2, h-2, blue[4]);
    fill(x+1, y+1, filled, h-2, health.main ? gold[2] : blue[8]);
    fill(x+1, y+1, filled, 1, health.main ? gold[4] : blue[10]);
    if (health.main) fill(x+1, y+h-2, filled, 1, gold[0]);
}

static void draw(terra_native_overlay::Raster& raster, int width, int height, bool playing) {
    if (!enabled()) return;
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
    auto project = [&](const auto& world) {
        return project_point(world, camera, w, h, 16 * terra_collision::unit);
    };

    if (lock_points_enabled) {
        // The acquisition scans at JUET 0601B9F0 and Rev A 0601E530 visit the
        // same 48 actors, including separate components of multipart enemies.
        // Preview their targetable state independent of the player's web sweep.
        for (unsigned slot = 0; slot < terra_collision::enemy_slots; ++slot) {
            const uint32_t actor = collision_layout.enemy_pool + slot * terra_collision::actor_size;
            if (!ld8(actor) || !ld8(actor + 2) || !(ld8(actor + 0x90) & 0x20)) continue;
            const auto center = project(terra_collision::read_vec(actor + 0x34));
            if (!center || !center->inside(w, h)) continue;
            const int x = int(std::floor(center->x)), y = int(std::floor(center->y));
            draw_lock_point(raster, x, y, width / w, height / h);
        }
    }
    if (!(base_enabled || awarded_enabled || pickup_enabled || health_enabled || enemy_health_enabled)) return;
    uint32_t palette[16];
    if (!vdp2_rank_palette(false, palette)) return; // Same native numeral tiles and palette as Rank.
    auto rect = [&](int x, int y, int right, int bottom, unsigned ink, float pulse, float opacity, LabelKind kind) {
        const uint32_t rgb = palette[ink];
        const auto tinted = pulse >= 0 ? award_ink(rgb, pulse) :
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
    std::array<AwardBox, terra_boss::max_slots + popup_capacity + 2> occupied;
    unsigned placed = 0;
    bool have_bars = false;
    auto label = [&](const SDL_FPoint& p, uint32_t value, LabelKind kind, unsigned num = 0, unsigned den = 0, float pulse = -1.f, float opacity = 1.f) {
        if (!has_visible_points(value)) return;
        const bool plus = kind == LabelKind::defeat;
        char text[28];
        const int bytes = point_label(text, sizeof text, value, kind, num, den);
        if (bytes <= 0 || bytes >= int(sizeof text)) return;
        const std::string_view content(text, std::size_t(bytes));
        const int bitmap_width = point_bitmap_edge(kind, point_columns(content) * 8);
        const int bitmap_height = point_bitmap_edge(kind, 8);
        if (bitmap_width > w || bitmap_height > h) return;
        int x = int(std::floor(p.x)) - bitmap_width / 2;
        int y = int(std::floor(p.y)) - (plus ? 4 : bitmap_height + 5);
        if (kind == LabelKind::bomb) {
            const auto box = place_living_award({x, y, bitmap_width, bitmap_height}, w, h,
                                                occupied.data(), have_bars ? placed : 0);
            if (!box) return;
            x = box->x;
            y = box->y;
        }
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
                                  ink, pulse, opacity, kind);
                    xx = end;
                }
            }
        }
    };

    if (awarded_enabled) {
        const uint64_t already_observed = observed_serial;
        terra_points::awards(collision_layout, [&](const auto& mark) {
            if (mark.serial <= already_observed) return;
            observed_serial = std::max(observed_serial, mark.serial);
            if (!has_visible_points(mark.points)) return; // Don't reserve space for a hidden label.
            if (tick - mark.tick >= popup_ticks) return;
            const auto p = project(mark.world);
            if (!p) return;
            char text[28];
            const int bytes = point_label(text, sizeof text, mark.points, LabelKind::defeat,
                                          mark.multiplier_numerator, mark.multiplier_denominator);
            if (bytes <= 0 || bytes >= int(sizeof text)) return;
            const int length = point_columns(std::string_view(text, std::size_t(bytes)));
            std::array<AwardBox, popups.size()> popup_boxes;
            const size_t oldest = popup_count == popups.size() ? 1 : 0;
            for (size_t i = oldest; i < popup_count; ++i) popup_boxes[i - oldest] = popups[i].box;
            const auto chosen = place_defeat(*p, w, h, length * 8, popup_boxes.data(), popup_count - oldest);
            if (!chosen) return;
            if (oldest) {
                std::move(popups.begin() + 1, popups.end(), popups.begin());
                --popup_count;
            }
            popups[popup_count++] = {*chosen, mark.points, mark.tick, mark.multiplier_numerator, mark.multiplier_denominator};
        });
    }

    // Place a target's score and meter as one unit. Reserve existing defeat
    // popups first so moving bars cannot drift over them as they fade.
    if (base_enabled || health_enabled || enemy_health_enabled) {
        struct LiveLabel {
            AwardBox preferred;
            terra_boss::Health health;
            uint32_t points;
            int text_width;
            unsigned slot;
            bool continuing;
        };
        constexpr int top_hud = 32, bottom_hud = 16;
        std::array<LiveLabel, terra_boss::max_slots> candidates;
        unsigned count = 0;
        terra_points::live_enemies(collision_layout, [&](const auto& mark) {
            const auto p = project(mark.world);
            if (!p || !p->inside(w, h)) return;
            const unsigned slot = (mark.owner - collision_layout.enemy_pool) / terra_points::actor_size;
            int text_width = 0;
            if (mark.points) {
                char text[28];
                const int bytes = point_label(text, sizeof text, mark.points, LabelKind::enemy_base);
                if (bytes > 0 && bytes < int(sizeof text))
                    text_width = point_columns(std::string_view(text, std::size_t(bytes))) * 8;
            }
            if (mark.health.main) text_width += text_width ? 36 : 32;
            const int box_w = std::max(text_width + (mark.health.main ? 2 : 0), meter_width(mark.health));
            const int box_h = (text_width ? 8 : 0) + meter_height(mark.health);
            if (box_w > w || box_h > h) return;
            // Clamp the anchor itself so entering the playfield doesn't leave
            // a bar carrying its old offset from the top score row.
            const int top = mark.health.current ? top_hud : 0;
            const int bottom = h - box_h - (mark.health.current ? bottom_hud + 1 : 0);
            if (bottom < top) return;
            const AwardBox wanted{std::clamp(int(p->x) - box_w / 2, 0, w - box_w),
                                  std::clamp(int(p->y) - box_h - 5, top, bottom), box_w, box_h};
            const auto& previous = live_offsets[slot];
            const bool continuing = previous.valid && std::abs(previous.x - wanted.x) <= 40 &&
                                                     std::abs(previous.y - wanted.y) <= 40;
            candidates[count++] = {wanted, mark.health, mark.points, text_width, slot, continuing};
            have_bars |= mark.health.current > 0;
        }, health_enabled, enemy_health_enabled);
        if (have_bars) {
            // Keep whole meters clear of the score, lives and credit rows.
            occupied[placed++] = {0, 0, w, top_hud - 1};
            occupied[placed++] = {0, h - bottom_hud, w, bottom_hud};
            for (size_t i = 0; i < popup_count; ++i) occupied[placed++] = popups[i].box;
        }
        std::sort(candidates.begin(), candidates.begin() + count, [](const LiveLabel& a, const LiveLabel& b) {
            if (a.health.main != b.health.main) return a.health.main;
            if (a.continuing != b.continuing) return a.continuing;
            if (a.points != b.points) return a.points > b.points;
            return a.slot < b.slot;
        });
        decltype(live_offsets) next{};
        for (unsigned i = 0; i < count; ++i) {
            const auto& current = candidates[i];
            const auto& previous = live_offsets[current.slot];
            const auto chosen = place_living_award(current.preferred, w, h, occupied.data(), placed,
                current.continuing ? previous.offset_x : 0, current.continuing ? previous.offset_y : 0);
            if (!chosen) continue;
            occupied[placed++] = *chosen;
            next[current.slot] = {true, current.preferred.x, current.preferred.y,
                                   chosen->x - current.preferred.x, chosen->y - current.preferred.y};
            const int center = chosen->x + chosen->w / 2;
            if (current.health.current)
                draw_meter(raster, width / w, height / h, *chosen, current.text_width, current.health);
            if (current.points) {
                const float x = float(center + (current.health.main ? 18 : 0));
                label({x, float(chosen->y + 13)}, current.points, LabelKind::enemy_base);
            }
        }
        live_offsets = next;
    }
    if (pickup_enabled) {
        unsigned painted = 0;
        terra_pickup_points::visible(collision_layout, [&](const auto& mark) {
            if (painted >= 48 || !has_visible_points(mark.points)) return;
            const auto p = project(mark.world);
            if (p && p->inside(w, h)) {
                label({p->x, p->y}, mark.points, LabelKind::bomb);
                ++painted;
            }
        });
    }
    if (awarded_enabled) {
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
