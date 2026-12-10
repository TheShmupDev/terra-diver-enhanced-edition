// Project observed game collision shapes directly into native game pixels.
#include "collision_overlay.h"
#include "hitbox_painter.h"
#include <cmath>

static constexpr auto collision_layout =
#ifdef TERRA_STV
    terra_collision::arcade;
#else
    terra_collision::saturn;
#endif

static void draw_collision_overlay(terra_native_overlay::Raster& raster, int width, int height) {
    const SDL_FRect dst{0, 0, float(width), float(height)};
    using namespace terra_collision;
    if (!enabled || !combat(collision_layout) || width <= 0 || height <= 0) return;
    const auto cam = read_vec(collision_layout.camera);
    const auto tick = ld32(collision_layout.tick);
    // The SH-2's native projection divides x/y minus the 16.16 camera
    // position by camera-z minus object-z, with a focal distance of 256.
    // Project in the source picture; scaling and CRT see the same pixels.
    const float sx = dst.w / (width >= 640 ? width / 2 : width);
    const float sy = dst.h / (height >= 384 ? height / 2 : height);
    const float cx = dst.x + dst.w / 2, cy = dst.y + dst.h / 2;
    auto project = [&](const Vec& p) -> SDL_FPoint {
        const float lens = 256.f / float(cam[2] - p[2]);
        return {cx + float(p[0] - cam[0]) * lens * sx, cy + float(p[1] - cam[1]) * lens * sy};
    };
    const auto planes = cam[2] - 16 * unit;
    auto line = [&](Vec a, Vec b, SDL_Color color) {
        if (a[2] >= planes && b[2] >= planes) return;
        if (a[2] >= planes) std::swap(a, b);
        if (b[2] >= planes) {
            const long double f = static_cast<long double>(planes - a[2]) / (b[2] - a[2]);
            b = {a[0] + int64_t((b[0] - a[0]) * f), a[1] + int64_t((b[1] - a[1]) * f), planes};
        }
        const auto p = project(a), q = project(b);
        raster.line(p, q, color);
    };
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
        painter.begin(raster, {cam, dst, sx, sy}, style);
        draw_shapes([&](const Shape& v) { painter.paint(v); });
        painter.flush();
        return;
    }

    // Preserve ordering: volume lines first, then projectile point marks.
    static std::vector<Shape> points;
    points.clear();
    auto paint = [&](const Shape& v) {
        if (terra_hitboxes::projectile_point(v)) {
            points.push_back(v);
            return;
        }
        const auto color = terra_hitboxes::colors[static_cast<unsigned>(v.role)];
        if (v.kind == Kind::Box) {
            for (unsigned i = 0; i < 8; ++i) {
                Vec a{};
                for (unsigned j = 0; j < 3; ++j) a[j] = (i & (1 << j)) ? v.high[j] : v.low[j];
                for (unsigned j = 0; j < 3; ++j) {
                    if (i & (1 << j)) continue;
                    Vec b = a;
                    b[j] = v.high[j];
                    line(a, b, color);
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
                    line(from, to, color);
                    from = to;
                }
            }
        } else if (v.low[2] < planes) {
            const auto p = project(v.low);
            const float arm = std::max(2.f, sx * 1.5f);
            raster.line({p.x - arm, p.y}, {p.x + arm, p.y}, color);
            raster.line({p.x, p.y - arm}, {p.x, p.y + arm}, color);
        }
    };
    draw_shapes(paint);
    if (!points.empty()) {
        painter.begin(raster, {cam, dst, sx, sy}, style);
        for (const auto& point : points) painter.paint(point);
    }
}
