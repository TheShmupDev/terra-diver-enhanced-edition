#pragma once
#include "collision_overlay.h"
#include "hitbox_style.h"
#include "native_overlay_raster.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <cmath>
#include <vector>

namespace terra_hitboxes {
inline constexpr SDL_Color colors[] = {{95,255,137,240}, {255,210,64,227},
                                       {91,224,255,240}, {255,82,151,245},
                                       {191,164,255,235}}; // Pickup (when the guest probe is available).

inline constexpr float outline_width(float height) {
    // Native game picture height, never the display/window/CRT work size.
    return std::clamp(2.25f * height / 1080.f, 2.f, 6.f);
}

inline constexpr bool projectile_point(const terra_collision::Shape& shape) {
    using namespace terra_collision;
    return shape.kind == Kind::Point &&
        (shape.role == Role::PlayerShot || shape.role == Role::EnemyShot);
}

inline constexpr float point_core(float physical_height) {
    return std::clamp(2.25f * physical_height / 1080.f, 1.75f, 4.50f);
}

inline constexpr float point_outline(float physical_height) {
    return std::clamp(1.5f * physical_height / 1080.f, 1.25f, 3.f);
}

struct PointLocator { float inner, outer, half_width; };
inline constexpr PointLocator point_locator(float physical_height) {
    const float scale = std::clamp(physical_height / 1080.f, 0.6f, 2.f);
    const float inner = point_core(physical_height) + point_outline(physical_height) + 2.75f * scale;
    return {inner, inner + 4.5f * scale, std::max(1.25f, 1.5f * scale)};
}

struct Projection {
    terra_collision::Vec camera;
    SDL_FRect destination;
    float sx, sy;
    SDL_FPoint screen(float x, float y, float depth) const {
        const float scale = 256.f / depth;
        return {destination.x + destination.w / 2 + x * scale * sx,
                destination.y + destination.h / 2 + y * scale * sy};
    }
    int64_t near_plane() const { return camera[2] - 16 * terra_collision::unit; }
    SDL_FPoint screen(const terra_collision::Vec& p) const {
        return screen(float(p[0] - camera[0]), float(p[1] - camera[1]), float(camera[2] - p[2]));
    }
};

inline constexpr unsigned circle_tiles = 24;
inline const auto circle = [] {
    std::array<std::array<double, 2>, circle_tiles> points{};
    for (unsigned i = 0; i < points.size(); ++i) {
        const double theta = i * (6.283185307179586 / points.size());
        points[i] = {std::cos(theta), std::sin(theta)};
    }
    return points;
}();

struct ConvexPolygon {
    // Near-plane clipping of three orthogonal arcs can emit two endpoints
    // per edge; reserve only fixed stack space for the worst case.
    static constexpr unsigned capacity = 2 * 3 * circle_tiles;
    std::array<SDL_FPoint, capacity> points;
    unsigned count = 0;
    void add(SDL_FPoint point) {
        assert(count < capacity);
        points[count++] = point;
    }
    static float cross(SDL_FPoint o, SDL_FPoint a, SDL_FPoint b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    }
    void hull() {
        if (count < 2) return;
        const auto first = points.begin(), last = first + count;
        std::sort(first, last, [](auto a, auto b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
        const auto end = std::unique(first, last, [](auto a, auto b) { return a.x == b.x && a.y == b.y; });
        if (end - first < 3) {
            count = unsigned(end - first);
            return;
        }
        std::array<SDL_FPoint, capacity * 2> hull;
        unsigned n = 0;
        auto push = [&](SDL_FPoint p, unsigned floor) {
            while (n >= floor + 2 && cross(hull[n - 2], hull[n - 1], p) <= 0) --n;
            hull[n++] = p;
        };
        for (auto it = first; it != end; ++it) push(*it, 0);
        const unsigned floor = n - 1;
        for (auto it = end - 1; it != first;) push(*--it, floor);
        count = n - 1;
        std::copy_n(hull.begin(), count, points.begin());
    }
};

inline void clip_edge(ConvexPolygon& result, const Projection& projection,
                      terra_collision::Vec a, terra_collision::Vec b) {
    const auto plane = projection.near_plane();
    if (a[2] > plane && b[2] > plane) return;
    if (a[2] > plane) std::swap(a, b);
    if (b[2] > plane) {
        const double f = double(plane - a[2]) / double(b[2] - a[2]);
        b = {a[0] + int64_t((b[0] - a[0]) * f), a[1] + int64_t((b[1] - a[1]) * f), plane};
    }
    result.add(projection.screen(a));
    result.add(projection.screen(b));
}

inline ConvexPolygon silhouette(const terra_collision::Shape& shape, const Projection& p) {
    using namespace terra_collision;
    ConvexPolygon result;
    if (shape.kind == Kind::Box) {
        if (shape.low[2] > p.near_plane()) return result;
        std::array<Vec, 8> corners;
        for (unsigned i = 0; i < corners.size(); ++i)
            for (unsigned j = 0; j < 3; ++j)
                corners[i][j] = (i & (1u << j)) ? shape.high[j] : shape.low[j];
        if (shape.high[2] <= p.near_plane()) {
            for (const auto& c : corners) result.add(p.screen(c));
        } else {
            for (unsigned i = 0; i < corners.size(); ++i)
                for (unsigned j = 0; j < 3; ++j)
                    if (!(i & (1u << j))) clip_edge(result, p, corners[i], corners[i | (1u << j)]);
        }
        result.hull();
    } else if (shape.kind == Kind::Sphere && shape.high[0] > 0) {
        const double r = double(shape.high[0]), d = double(p.camera[2] - shape.low[2]);
        const double near_clip = double(16 * unit);
        if (d + r < near_clip) return result;
        if (d - r >= near_clip) {
            // Tangent circle of the sphere's viewing cone: the projected
            // silhouette is an ellipse, including when the sphere is off-axis.
            const double x = double(shape.low[0] - p.camera[0]), y = double(shape.low[1] - p.camera[1]);
            const double norm = std::sqrt(x*x + y*y + d*d), xn = x/norm, yn = y/norm, zn = d/norm;
            const double u_len = std::sqrt(d*d + x*x), ux = d/u_len, uz = -x/u_len;
            const double vx = yn*uz, vy = zn*ux - xn*uz, vz = -yn*ux;
            const double k = 1 - (r/norm)*(r/norm), radius = r*std::sqrt(k);
            for (const auto& c : circle) {
                const double a = c[0] * radius, b = c[1] * radius;
                result.add(p.screen(float(x*k + a*ux + b*vx), float(y*k + b*vy), float(d*k + a*uz + b*vz)));
            }
            // The projected contour remains convex and already ordered.
        } else {
            // An intersecting sphere uses the same clipped world-space arcs
            // as Wireframe, without ever projecting through the near plane.
            for (unsigned axis = 0; axis < 3; ++axis) {
                const auto a = (axis + 1) % 3, b = (axis + 2) % 3;
                auto point = [&](unsigned i) {
                    auto q = shape.low;
                    q[a] += int64_t(circle[i][0] * r);
                    q[b] += int64_t(circle[i][1] * r);
                    return q;
                };
                auto prev = point(circle_tiles - 1);
                for (unsigned i = 0; i < circle_tiles; ++i) {
                    const auto next = point(i);
                    clip_edge(result, p, prev, next);
                    prev = next;
                }
            }
            result.hull();
        }
    } else if (shape.low[2] <= p.near_plane()) {
        result.add(p.screen(shape.low));
    }
    return result;
}

class Deduplicate {
    static constexpr size_t size = 4096;
    std::array<terra_collision::Shape, size> entries;
    std::array<bool, size> used{};
  public:
    void clear() { used.fill(false); }
    bool first(const terra_collision::Shape& s) {
        uint64_t h = uint64_t(s.kind) * 5 + uint64_t(s.role);
        auto mix = [&](int64_t n) {
            h ^= uint64_t(n) * 0x9e3779b97f4a7c15ULL;
            h = (h << 15 | h >> 49) * 0xbf58476d1ce4e5b9ULL;
        };
        // Most guest positions are quantized; include high bits before taking
        // the power-of-two table index. Owner is intentionally not visual.
        for (auto n : s.low) mix(n);
        for (auto n : s.high) mix(n);
        h ^= h >> 31;
        for (unsigned i = 0; i < size; ++i) {
            const size_t index = (size_t(h) + i) & (size - 1);
            if (!used[index]) {
                used[index] = true;
                entries[index] = s;
                return true;
            }
            const auto& t = entries[index];
            if (t.kind == s.kind && t.role == s.role && t.low == s.low && t.high == s.high)
                return false;
        }
        return true;
    }
};

class Painter {
    static constexpr unsigned batch = 16384;
    std::vector<SDL_Vertex> vertices;
    Deduplicate unique;
    SDL_Renderer* renderer = nullptr;
    terra_native_overlay::Raster* raster = nullptr;
    Projection project{};
    Style style = default_style;

    void tri(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FColor color) {
        if (raster) { raster->triangle(a,b,c,color); return; }
        if (vertices.size() + 3 > batch) flush();
        vertices.push_back({a, color, {}});
        vertices.push_back({b, color, {}});
        vertices.push_back({c, color, {}});
    }

    void quad(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_FColor color) {
        tri(a, b, c, color);
        tri(a, c, d, color);
    }

    template<class Point>
    void solid(unsigned count, Point point, SDL_FColor color) {
        // Walk the two monotone edges together. This avoids a corner fan
        // where many skinny triangles each span most of a circle's height
        // (expensive on software and tile-based renderers).
        auto earlier = [](SDL_FPoint a, SDL_FPoint b) {
            return a.y != b.y ? a.y < b.y : a.x < b.x;
        };
        unsigned top = 0, bottom = 0;
        for (unsigned i = 1; i < count; ++i) {
            if (earlier(point(i), point(top))) top = i;
            if (earlier(point(bottom), point(i))) bottom = i;
        }
        auto forward = [&](unsigned i) { return (i + 1) % count; };
        auto backward = [&](unsigned i) { return i ? i - 1 : count - 1; };
        unsigned a = top, b = top;
        while (a != bottom || b != bottom) {
            const auto next_a = forward(a), next_b = backward(b);
            if (a != bottom && (b == bottom || earlier(point(next_a), point(next_b)))) {
                if (a != b && next_a != b) tri(point(a), point(next_a), point(b), color);
                a = next_a;
            } else {
                if (a != b && next_b != a) tri(point(a), point(next_b), point(b), color);
                b = next_b;
            }
        }
    }

    void point_marker(SDL_FPoint p, SDL_Color c) {
        if (raster) { raster->point(p, c); return; }
        // Legacy geometry for the renderer-only diagnostic painter.
        // In gameplay the native raster path above has no locator marks.
        // A screen-space diamond marks one projected coordinate. It is not
        // a collision radius and deliberately does not scale with world depth
        // or with the CRT render target.
        const float height = project.destination.h;
        const float center = point_core(height);
        auto diamond = [&](float radius, SDL_FColor tone) {
            quad({p.x,p.y-radius}, {p.x+radius,p.y}, {p.x,p.y+radius}, {p.x-radius,p.y}, tone);
        };
        constexpr SDL_FColor shadow{16/255.f, 12/255.f, 25/255.f, 1.f};
        constexpr SDL_FColor highlight{1.f, 247/255.f, 230/255.f, 1.f};
        diamond(center + point_outline(height), shadow);
        diamond(center, {c.r/255.f, c.g/255.f, c.b/255.f, 1.f});
        // Detached axial ticks locate the point across busy footage. The
        // surrounding gap and missing corners intentionally indicate no area.
        const auto [inner, outer, w] = point_locator(height);
        auto tick = [&](float x0, float y0, float x1, float y1, SDL_FColor tone) {
            quad({p.x+x0,p.y+y0}, {p.x+x1,p.y+y0}, {p.x+x1,p.y+y1}, {p.x+x0,p.y+y1}, tone);
        };
        tick(-w, -outer, w, -inner, highlight);
        tick(-w, inner, w, outer, highlight);
        tick(-outer, -w, -inner, w, shadow);
        tick(inner, -w, outer, w, shadow);
    }

    void cross(SDL_FPoint p, float sx, float half, SDL_FColor color) {
        const float arm = std::max(half * 2, std::max(2.f, sx * 1.5f));
        auto rect = [&](float x0, float y0, float x1, float y1) {
            quad({x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}, color);
        };
        rect(p.x-arm, p.y-half, p.x+arm, p.y+half);
        rect(p.x-half, p.y-arm, p.x+half, p.y-half);
        rect(p.x-half, p.y+half, p.x+half, p.y+arm);
    }

    void outline(const ConvexPolygon& poly, float half, SDL_FColor color) {
        struct Pair { SDL_FPoint in, out; };
        std::array<Pair, ConvexPolygon::capacity> band;
        const auto n = poly.count;
        auto point = [&](unsigned i) { return poly.points[i % n]; };
        auto normal = [](SDL_FPoint a, SDL_FPoint b) {
            const float x = b.x-a.x, y = b.y-a.y, length = std::sqrt(x*x+y*y);
            return length > .001f ? SDL_FPoint{y/length, -x/length} : SDL_FPoint{};
        };
        // Polygon order is positive (same as sorting/hull, or the tangent
        // circle). Clamp corner mitres to avoid huge spikes on thin shapes.
        auto before = normal(point(n-1), point(0));
        float twice_area = 0, inset_twice_area = 0;
        for (unsigned i = 0; i < n; ++i) {
            const auto p = point(i);
            const auto after = normal(p, point(i+1));
            const float scale = half / std::max(.45f, 1.f + before.x*after.x + before.y*after.y);
            const float x = (before.x+after.x)*scale, y = (before.y+after.y)*scale;
            band[i] = {{p.x-x,p.y-y},{p.x+x,p.y+y}};
            before = after;
            if (i) twice_area += ConvexPolygon::cross(point(0), point(i-1), p);
        }
        for (unsigned i = 1; i < n; ++i)
            inset_twice_area += ConvexPolygon::cross(band[0].in, band[i-1].in, band[i].in);
        // Tiny hulls don't have room for a ring. A solid outer contour is
        // easier to see than overlapping translucent stroke segments.
        bool valid_ring = inset_twice_area > 0 && inset_twice_area < twice_area;
        for (unsigned i = 0; valid_ring && i < n; ++i) {
            const auto a = point(i), b = point(i+1), in = band[i].in, next = band[(i+1)%n].in;
            valid_ring = (b.x-a.x)*(next.x-in.x)+(b.y-a.y)*(next.y-in.y) > 0;
        }
        if (!valid_ring) {
            solid(n, [&](unsigned i) { return band[i].out; }, color);
            return;
        }
        for (unsigned i = 0; i < n; ++i) {
            const auto a = band[i], b = band[(i+1) % n];
            quad(a.in,a.out,b.out,b.in,color);
        }
    }

  public:
    void begin(SDL_Renderer* r, Projection p, Style mode) {
        raster = nullptr;
        renderer = r;
        project = p;
        style = mode;
        vertices.clear();
        if (vertices.capacity() < batch) vertices.reserve(batch);
        unique.clear();
    }

    void begin(terra_native_overlay::Raster& r, Projection p, Style mode) {
        raster = &r;
        renderer = nullptr;
        project = p;
        style = mode;
        vertices.clear();
        unique.clear();
    }

    void flush() {
        if (vertices.empty()) return;
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), int(vertices.size()), nullptr, 0);
        vertices.clear();
    }

    void paint(const terra_collision::Shape& shape) {
        if (!unique.first(shape)) return;
        const auto c = colors[static_cast<unsigned>(shape.role)];
        if (projectile_point(shape)) {
            if (shape.low[2] < project.near_plane()) point_marker(project.screen(shape.low), c);
            return;
        }
        const auto poly = silhouette(shape, project);
        if (!poly.count) return;
        const bool filled = style == Style::Filled;
        const SDL_FColor color{c.r/255.f,c.g/255.f,c.b/255.f,filled ? .40f : c.a/255.f};
        const float half = outline_width(project.destination.h) / 2;
        if (poly.count < 3) {
            if (poly.count == 1) cross(poly.points[0], project.sx, half, color);
            else {
                const auto a = poly.points[0], b = poly.points[1];
                const float dx=b.x-a.x, dy=b.y-a.y, len=std::sqrt(dx*dx+dy*dy);
                if (len <= .001f) { cross(a, project.sx, half, color); return; }
                const float nx=-dy*half/len, ny=dx*half/len;
                quad({a.x+nx,a.y+ny},{b.x+nx,b.y+ny},{b.x-nx,b.y-ny},{a.x-nx,a.y-ny},color);
            }
            return;
        }
        if (filled) solid(poly.count, [&](unsigned i) { return poly.points[i]; }, color);
        else outline(poly,half,color);
    }
};
} // namespace terra_hitboxes
