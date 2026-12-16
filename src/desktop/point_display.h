#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>

namespace terra_point_display {
inline constexpr char lock_points_key[] = "show_lock_on_points";
inline constexpr char lock_points_label[] = "Show Lock-On Points";
inline constexpr char base_key[] = "show_enemy_base_points";
inline constexpr char awarded_key[] = "show_enemy_awarded_points";
inline constexpr char pickup_key[] = "show_pickup_points";
inline constexpr char health_key[] = "show_boss_health";
inline constexpr char health_label[] = "Boss health";
inline constexpr char enemy_health_key[] = "show_enemy_health";
inline constexpr char enemy_health_label[] = "Show enemy health bars";
inline constexpr char pickup_label[] = "Show bomb points";
inline constexpr char pickup_label_ja[] = "ボムの得点を表示";
inline constexpr char pickup_help[] = "Show the points each bomb is worth right now.";
inline constexpr char pickup_help_ja[] = "ボムを取ったときの得点を表示します。";
inline constexpr char base_label[] = "Enemy base points";
inline constexpr char awarded_label[] = "Points earned on defeat";
inline constexpr bool has_visible_points(uint32_t value) { return value != 0; }
// The numerator/denominator describe the verified native branch, not an
// inferred ratio of displayed scores. Omitting a factor is intentional.
enum class LabelKind { enemy_base, defeat, bomb };
inline int point_label(char* out, std::size_t size, uint32_t value, LabelKind kind,
                       unsigned numerator = 0, unsigned denominator = 0) {
    const bool award = kind == LabelKind::defeat;
    char points[16];
    if (value < 500) {
        std::snprintf(points, sizeof points, "%u", value);
    } else {
        const unsigned whole = value / 1000;
        unsigned fraction = value % 1000;
        if (fraction == 0) {
            std::snprintf(points, sizeof points, "%uk", whole);
        } else {
            int digits = 3;
            while (fraction % 10 == 0) { fraction /= 10; --digits; }
            std::snprintf(points, sizeof points, "%u.%0*uk", whole, digits, fraction);
        }
    }
    if (!award) return std::snprintf(out, size, "%s", points);
    if (!numerator || !denominator) return std::snprintf(out, size, "+%s", points);
    if (denominator == 1)
        return std::snprintf(out, size, "+%s (\xC3\x97%u)", points, numerator);
    return std::snprintf(out, size, "+%s (\xC3\x97%u/%u)", points, numerator, denominator);
}

inline constexpr unsigned times_glyph = 0xD7;
inline unsigned point_glyph(std::string_view label, std::size_t& offset) {
    const auto ch = static_cast<unsigned char>(label[offset++]);
    // The atlas has an authenticated printable ASCII range only. Accept
    // exactly the UTF-8 multiplication sign as one non-ASCII glyph cell.
    if (ch == 0xC3 && offset < label.size() && static_cast<unsigned char>(label[offset]) == 0x97) {
        ++offset;
        return times_glyph;
    }
    return ch;
}
inline int point_columns(std::string_view label) {
    int count = 0;
    for (std::size_t i = 0; i < label.size(); ++count) point_glyph(label, i);
    return count;
}
// Simple centred diagonals matching the native 8×8 numeral stroke weight.
inline constexpr uint8_t times_mark[8] = {0, 0, 0x22, 0x14, 0x08, 0x14, 0x22, 0};

// Two short highlights, only on the glyph ink. Neither the popup nor the
// surrounding picture blinks off, and the final fade starts after both.
inline constexpr float award_glint(uint32_t age) {
    constexpr uint32_t rise = 3, end = 14;
    if (age < rise) return float(age) / float(rise);
    if (age >= end) return 0.f;
    const float tail = float(end - age) / float(end - rise);
    return tail * tail;
}
inline constexpr float award_pulse(uint32_t age) {
    constexpr uint32_t second = 21;
    return age < second ? award_glint(age + 1) : award_glint(age - second);
}

struct InkRGB { float r, g, b; };
inline constexpr float native_ink_tone(uint32_t rgb) {
    return (54 * ((rgb >> 16) & 255) + 183 * ((rgb >> 8) & 255) + 19 * (rgb & 255)) / (256.f * 255.f);
}
inline constexpr InkRGB living_ink(uint32_t rgb) {
    // Static steel blue, lighter than the background while retaining
    // the native glyph's dimmer shades and dark outline.
    const float tone = native_ink_tone(rgb);
    return {tone * .50f, tone * .70f, tone * .92f};
}
// Bombs alone use stationary acid lime, distinct from steel blue and teal.
inline constexpr InkRGB bomb_ink(uint32_t rgb) {
    const float tone = native_ink_tone(rgb);
    return {tone * .75f, tone, tone * .10f};
}
inline constexpr int point_bitmap_edge(LabelKind kind, int pixel) {
    return kind == LabelKind::bomb ? (pixel * 3 + 1) / 2 : pixel;
}
inline constexpr InkRGB award_ink(uint32_t rgb, float pulse) {
    // Every defeat uses the same original teal range. The multiplier is
    // still reported by verified text, never by inferred color.
    const float tone = native_ink_tone(rgb);
    return {tone * (.26f + .43f * pulse),
            tone * (.72f + .28f * pulse),
            tone * (.63f + .32f * pulse)};
}

inline constexpr uint32_t popup_ticks = 52;
inline constexpr float award_opacity(uint32_t age) {
    constexpr uint32_t fade = 16;
    if (age >= popup_ticks) return 0.f;
    if (age <= popup_ticks - fade) return 1.f;
    const float t = float(popup_ticks - age) / float(fade);
    return t * t * (3.f - 2.f * t);
}

// Native-picture coordinates. Choose once when the popup is born; survivors
// don't jump when others disappear and display resizing just scales the box.
inline constexpr std::size_t popup_capacity = 24;
struct AwardBox { int x, y, w, h; };
struct ProjectedPoint {
    float x, y;
    bool inside(int w, int h) const { return x >= 0 && y >= 0 && x < w && y < h; }
};

template<class Vec>
inline std::optional<ProjectedPoint> project_point(const Vec& world, const Vec& camera, int w, int h,
                                                  int64_t nearest_depth) {
    if (w <= 0 || h <= 0 || nearest_depth <= 0) return std::nullopt;
    const int64_t depth = int64_t(camera[2]) - int64_t(world[2]);
    if (depth < nearest_depth) return std::nullopt;
    const float f = 256.f / float(depth);
    const ProjectedPoint p{w / 2.f + float(int64_t(world[0]) - int64_t(camera[0])) * f,
                           h / 2.f + float(int64_t(world[1]) - int64_t(camera[1])) * f};
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) return std::nullopt;
    return p;
}
inline int award_overlap(const AwardBox& a, const AwardBox& b, int gap = 0) {
    const int x = std::min(a.x + a.w + gap, b.x + b.w)
                - std::max(a.x - gap, b.x);
    const int y = std::min(a.y + a.h + gap, b.y + b.h)
                - std::max(a.y - gap, b.y);
    return x > 0 && y > 0 ? x * y : 0;
}
inline AwardBox place_award(AwardBox wanted, int viewport_w, int viewport_h,
                            const AwardBox* occupied, std::size_t count) {
    const int max_x = std::max(0, viewport_w - wanted.w);
    const int max_y = std::max(0, viewport_h - wanted.h);
    wanted.x = std::clamp(wanted.x, 0, max_x);
    wanted.y = std::clamp(wanted.y, 0, max_y);
    auto penalty = [&](const AwardBox& candidate) {
        int sum = 0;
        for (std::size_t i = 0; i < count; ++i) sum += award_overlap(candidate, occupied[i], 2);
        return sum;
    };
    AwardBox best = wanted;
    int best_penalty = penalty(best), best_distance = 0;
    if (!best_penalty) return best;
    constexpr int xs[] = {0, -8, 8, -16, 16, -32, 32, -64, 64};
    constexpr int ys[] = {0, -10, 10, -20, 20, -30, 30, -40, 40};
    const auto magnitude = [](int n) { return n > 0 ? n : -n; };
    for (const int dx : xs) for (const int dy : ys) {
        AwardBox candidate{std::clamp(wanted.x + dx, 0, max_x),
                           std::clamp(wanted.y + dy, 0, max_y), wanted.w, wanted.h};
        const int distance = magnitude(wanted.x - candidate.x) + magnitude(wanted.y - candidate.y);
        if (best_penalty == 0 && distance >= best_distance) continue;
        const int score = penalty(candidate);
        if (score < best_penalty || (score == best_penalty && distance < best_distance)) {
            best = candidate;
            best_penalty = score;
            best_distance = distance;
        }
    }
    return best;
}

// Keep off-screen awards inside the nearest edge/corner of the game picture.
// Prioritize sliding along that edge for simultaneous awards; only move into
// the playfield if all nearby edge placements would collide.
inline std::optional<AwardBox> place_defeat(ProjectedPoint p, int w, int h, int text_w,
                                          const AwardBox* occupied, std::size_t count) {
    constexpr int text_h = 8;
    if (w <= 0 || h < text_h || text_w <= 0 || text_w > w || !std::isfinite(p.x) || !std::isfinite(p.y))
        return std::nullopt;
    if (p.inside(w, h))
        return place_award({int(p.x) - text_w/2, int(p.y) - 4, text_w, text_h}, w, h, occupied, count);

    const bool left = p.x < 0, right = p.x >= w, top = p.y < 0, bottom = p.y >= h;
    const int pad_x = std::min(3, (w - text_w)/2), pad_y = std::min(3, (h - text_h)/2);
    const int max_x = w - text_w - pad_x, max_y = h - text_h - pad_y;
    const auto pixel = [](float value, int limit) { return int(std::clamp(value, 0.f, float(limit))); };
    const AwardBox wanted{
        std::clamp(pixel(p.x, w) - text_w/2, pad_x, max_x),
        std::clamp(pixel(p.y, h) - 4, pad_y, max_y), text_w, text_h};
    const auto overlaps = [&](const AwardBox& a) {
        for (std::size_t i = 0; i < count; ++i)
            if (award_overlap(a, occupied[i], 2)) return true;
        return false;
    };
    if (!overlaps(wanted)) return wanted;
    for (int distance = 4; distance <= 64; distance += 4) {
        for (int delta : {-distance, distance}) {
            if (left || right) {
                const auto candidate = AwardBox{wanted.x, wanted.y + delta, text_w, text_h};
                if (candidate.y >= pad_y && candidate.y <= max_y && !overlaps(candidate)) return candidate;
            }
            if (top || bottom) {
                const auto candidate = AwardBox{wanted.x + delta, wanted.y, text_w, text_h};
                if (candidate.x >= pad_x && candidate.x <= max_x && !overlaps(candidate)) return candidate;
            }
        }
    }
    // Fall back to the same bounded spacing search as an on-screen defeat,
    // in a rectangle inset by the edge padding.
    std::array<AwardBox, popup_capacity> padded{};
    count = std::min(count, padded.size());
    for (std::size_t i = 0; i < count; ++i) {
        padded[i] = occupied[i];
        padded[i].x -= pad_x;
        padded[i].y -= pad_y;
    }
    auto box = place_award({wanted.x-pad_x, wanted.y-pad_y, text_w, text_h}, w-2*pad_x, h-2*pad_y,
                           padded.data(), count);
    box.x += pad_x;
    box.y += pad_y;
    return box;
}

// Prefer the nearest stable offset. Dense multi-part bosses may fill every
// nearby row, especially at the edge of the playfield.
inline std::optional<AwardBox> place_living_award(AwardBox wanted, int viewport_w, int viewport_h,
                                                   const AwardBox* occupied, std::size_t count,
                                                   int prior_x = 0, int prior_y = 0) {
    if (wanted.w > viewport_w || wanted.h > viewport_h) return std::nullopt;
    const int max_x = viewport_w - wanted.w, max_y = viewport_h - wanted.h;
    wanted.x = std::clamp(wanted.x, 0, max_x);
    wanted.y = std::clamp(wanted.y, 0, max_y);
    const auto magnitude = [](int n) { return n > 0 ? n : -n; };
    auto test = [&](int dx, int dy) -> std::optional<AwardBox> {
        AwardBox candidate{wanted.x + dx, wanted.y + dy, wanted.w, wanted.h};
        if (candidate.x < 0 || candidate.y < 0 || candidate.x > max_x || candidate.y > max_y)
            return std::nullopt;
        for (std::size_t i = 0; i < count; ++i)
            if (award_overlap(candidate, occupied[i], 1)) return std::nullopt;
        return candidate;
    };
    if (magnitude(prior_x) <= 12 && magnitude(prior_y) <= 27)
        if (const auto held = test(prior_x, prior_y)) return held;
    if (const auto anchored = test(0, 0)) return anchored;
    constexpr int xs[] = {0, -6, 6, -12, 12};
    const int row = wanted.h + 1;
    const int ys[] = {0, -row, row, -2*row, 2*row, -3*row, 3*row};
    std::optional<AwardBox> best;
    int distance = 40;
    for (const int dy : ys) for (const int dx : xs) {
        const int cost = magnitude(dx) + magnitude(dy);
        if (!cost || cost >= distance) continue;
        if (const auto candidate = test(dx, dy)) {
            best = candidate;
            distance = cost;
        }
    }
    if (best) return best;

    // Search the next free column on each side of the anchor. Skip whole
    // occupied spans, and stop when another row cannot improve the distance.
    distance = viewport_w + viewport_h;
    for (int step = 0; step <= max_y && step < distance; step += wanted.h + 1) {
        for (int dy : {-step, step}) {
            const int y = wanted.y + dy;
            if (y < 0 || y > max_y) continue;
            for (int dir : {-1, 1}) {
                AwardBox box{wanted.x, y, wanted.w, wanted.h};
                while (box.x >= 0 && box.x <= max_x && magnitude(box.x - wanted.x) + step < distance) {
                    int next = box.x;
                    for (std::size_t i = 0; i < count; ++i) {
                        const auto& other = occupied[i];
                        if (!award_overlap(box, other, 1)) continue;
                        next = dir < 0 ? std::min(next, other.x - box.w - 1)
                                       : std::max(next, other.x + other.w + 1);
                    }
                    if (next == box.x) {
                        best = box;
                        distance = magnitude(box.x - wanted.x) + step;
                        break;
                    }
                    box.x = next;
                }
            }
            if (!step) break;
        }
    }
    return best;
}

// Compact 8x8 fallback glyphs for symbols and the thousands suffix;
// the score digits always come from the active native HUD.
inline constexpr char auxiliary[] = "+()/.k";
inline constexpr std::size_t auxiliary_count = sizeof auxiliary - 1;
inline constexpr uint8_t fallback[][8] = {
    {0, 0, 0x10, 0x10, 0x78, 0x10, 0x10, 0},
    {0, 0x08, 0x10, 0x10, 0x10, 0x10, 0x08, 0},
    {0, 0x20, 0x10, 0x10, 0x10, 0x10, 0x20, 0},
    {0, 0x04, 0x08, 0x08, 0x10, 0x20, 0x20, 0},
    {0, 0, 0, 0, 0, 0, 0x18, 0x18}, // Period.
    {0, 0x40, 0x40, 0x48, 0x50, 0x60, 0x50, 0x48}, // Lowercase k.
};
static_assert(sizeof fallback / sizeof fallback[0] == auxiliary_count);
} // namespace terra_point_display
