// Draw after the game texture (including its CRT treatment) and before the
// pause UI. Neither the raw screenshot buffer nor the replay renderer changes.
#include "collision_overlay.h"
#include "hitbox_painter.h"
#include <cmath>

static constexpr auto collision_layout =
#ifdef TERRA_STV
    terra_collision::arcade;
#else
    terra_collision::saturn;
#endif

static void draw_collision_overlay(const SDL_FRect& dst) {
    using namespace terra_collision;
    if (!enabled || !combat(collision_layout)) return;
    const auto cam = read_vec(collision_layout.camera);
    const auto tick = ld32(collision_layout.tick);
    // The SH-2's native projection divides x/y minus the 16.16 camera
    // position by camera-z minus object-z, with a focal distance of 256.
    // Draw in fitted viewport coordinates. This shares the exact destination
    // transform with the picture in every CRT and picture-size mode.
    const float sx = dst.w / (g_tex_w >= 640 ? g_tex_w / 2 : g_tex_w);
    const float sy = dst.h / (g_tex_h >= 384 ? g_tex_h / 2 : g_tex_h);
    const float cx = dst.x + dst.w / 2, cy = dst.y + dst.h / 2;
    auto project = [&](const Vec& p) -> SDL_FPoint {
        const float lens = 256.f / float(cam[2] - p[2]);
        return {cx + float(p[0] - cam[0]) * lens * sx, cy + float(p[1] - cam[1]) * lens * sy};
    };
    const auto planes = cam[2] - 16 * unit;
    auto line = [&](Vec a, Vec b) {
        if (a[2] >= planes && b[2] >= planes) return;
        if (a[2] >= planes) std::swap(a, b);
        if (b[2] >= planes) {
            const long double f = static_cast<long double>(planes - a[2]) / (b[2] - a[2]);
            b = {a[0] + int64_t((b[0] - a[0]) * f), a[1] + int64_t((b[1] - a[1]) * f), planes};
        }
        const auto p = project(a), q = project(b);
        SDL_RenderLine(g_ren, p.x, p.y, q.x, q.y);
    };
    const SDL_Rect clip{int(std::ceil(dst.x)), int(std::ceil(dst.y)), int(std::floor(dst.w)), int(std::floor(dst.h))};
    const bool was_clipped = SDL_RenderClipEnabled(g_ren);
    SDL_Rect previous{};
    if (was_clipped) SDL_GetRenderClipRect(g_ren, &previous);
    SDL_SetRenderClipRect(g_ren, &clip);
    auto draw_shapes = [&](auto&& draw) {
        registered(collision_layout, terra_preview_sprites, draw);
        const auto& previous_q = completed_queries();
        const auto& q = terra_preview_sprites || !previous_q.count ? active_queries() : previous_q;
        if (q.tick == tick || (q.tick && q.tick + 1 == tick))
            for (unsigned i = 0; i < q.count; ++i) draw(q.shapes[i]);
        visible_pickups(collision_layout, draw);
    };
    const auto style = terra_hitboxes::style_from_setting(g_settings.get("display", terra_hitboxes::style_key));
    static terra_hitboxes::Painter painter;
    if (style != terra_hitboxes::Style::Wireframe) {
        painter.begin(g_ren, {cam, dst, sx, sy}, style);
        draw_shapes([&](const Shape& v) { painter.paint(v); });
        painter.flush();
        SDL_SetRenderClipRect(g_ren, was_clipped ? &previous : nullptr);
        return;
    }

    // Preserve the original line rasterization and order for volume shapes.
    // Collect projectile points into one small geometry batch above the lines.
    bool points = false;
    auto paint = [&](const Shape& v) {
        if (terra_hitboxes::projectile_point(v)) {
            if (!points) {
                painter.begin(g_ren, {cam, dst, sx, sy}, style);
                points = true;
            }
            painter.paint(v);
            return;
        }
        const auto color = terra_hitboxes::colors[static_cast<unsigned>(v.role)];
        SDL_SetRenderDrawColor(g_ren, color.r, color.g, color.b, color.a);
        if (v.kind == Kind::Box) {
            for (unsigned i = 0; i < 8; ++i) {
                Vec a{};
                for (unsigned j = 0; j < 3; ++j) a[j] = (i & (1 << j)) ? v.high[j] : v.low[j];
                for (unsigned j = 0; j < 3; ++j) {
                    if (i & (1 << j)) continue;
                    Vec b = a;
                    b[j] = v.high[j];
                    line(a, b);
                }
            }
        } else if (v.kind == Kind::Sphere && v.high[0] > 0) {
            // Three orthogonal great circles in world space, not sprite bounds.
            constexpr unsigned steps = 24;
            static const auto circle = [] {
                std::array<std::array<double, 2>, steps> points{};
                for (unsigned i = 0; i != steps; ++i) {
                    const double theta = i * (6.283185307179586 / steps);
                    points[i] = {std::cos(theta), std::sin(theta)};
                }
                return points;
            }();
            for (unsigned axis = 0; axis != 3; ++axis) {
                const auto a = (axis + 1) % 3, b = (axis + 2) % 3;
                auto vertex = [&](unsigned i) {
                    Vec p = v.low;
                    p[a] += int64_t(circle[i][0] * v.high[0]);
                    p[b] += int64_t(circle[i][1] * v.high[0]);
                    return p;
                };
                Vec from = vertex(steps - 1);
                for (unsigned i = 0; i != steps; ++i) {
                    const Vec to = vertex(i);
                    line(from, to);
                    from = to;
                }
            }
        } else if (v.low[2] < planes) {
            const auto p = project(v.low);
            const float arm = std::max(2.f, sx * 1.5f);
            SDL_RenderLine(g_ren, p.x - arm, p.y, p.x + arm, p.y);
            SDL_RenderLine(g_ren, p.x, p.y - arm, p.x, p.y + arm);
        }
    };
    draw_shapes(paint);
    if (points) painter.flush();
    SDL_SetRenderClipRect(g_ren, was_clipped ? &previous : nullptr);
}
