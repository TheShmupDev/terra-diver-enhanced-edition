#include "../src/desktop/point_display.h"
#include <cassert>
#include <string_view>

int main() {
    using terra_point_display::point_label;
    using Kind = terra_point_display::LabelKind;
    char label[28];
    auto check = [&](uint32_t points, Kind kind, unsigned num, unsigned den, std::string_view expected) {
        assert(point_label(label, sizeof label, points, kind, num, den) == int(expected.size()));
        assert(expected == label);
    };
    check(5000, Kind::enemy_base, 1, 2, "5k");
    check(0, Kind::enemy_base, 0, 0, "0");
    check(499, Kind::enemy_base, 0, 0, "499");
    check(500, Kind::enemy_base, 0, 0, "0.5k");
    check(500, Kind::bomb, 0, 0, "0.5k");
    check(501, Kind::enemy_base, 0, 0, "0.501k");
    check(750, Kind::enemy_base, 0, 0, "0.75k");
    check(999, Kind::enemy_base, 0, 0, "0.999k");
    check(1000, Kind::enemy_base, 0, 0, "1k");
    check(1000, Kind::defeat, 2, 1, "+1k (×2)");
    check(1000, Kind::defeat, 1, 4, "+1k (×1/4)");
    check(1000, Kind::defeat, 0, 0, "+1k");
    check(1000, Kind::bomb, 0, 0, "1k");
    check(1001, Kind::bomb, 0, 0, "1.001k");
    check(1001, Kind::enemy_base, 0, 0, "1.001k");
    check(1020, Kind::enemy_base, 0, 0, "1.02k");
    check(655371, Kind::enemy_base, 0, 0, "655.371k");
    check(UINT32_MAX, Kind::defeat, 125, 4, "+4294967.295k (×125/4)");
    check(5000, Kind::defeat, 1, 2, "+5k (×1/2)");
    check(2500, Kind::defeat, 1, 4, "+2.5k (×1/4)");
    check(10000, Kind::defeat, 1, 1, "+10k (×1)");
    check(20000, Kind::defeat, 2, 1, "+20k (×2)");
    check(30000, Kind::defeat, 3, 1, "+30k (×3)");
    check(40000, Kind::defeat, 4, 1, "+40k (×4)");
    check(0, Kind::defeat, 1, 2, "+0 (×1/2)");
    check(500, Kind::defeat, 1, 2, "+0.5k (×1/2)");
    assert(terra_point_display::point_columns("+2k (×2)") == 8);
    assert(terra_point_display::point_columns("+0.5k (×1/2)") == 12);
    std::size_t glyph_offset = 0;
    assert(terra_point_display::point_glyph("×2", glyph_offset) == terra_point_display::times_glyph && glyph_offset == 2);
    for (const int row : {2, 3, 4, 5, 6})
        assert(terra_point_display::times_mark[row] != 0);
    static_assert(!terra_point_display::has_visible_points(0));
    static_assert(terra_point_display::has_visible_points(1));
    check(1250, Kind::defeat, 0, 0, "+1.25k");
    check(1250, Kind::defeat, 3, 0, "+1.25k");
    using terra_point_display::award_ink;
    using terra_point_display::award_pulse;
    const auto seafoam = award_ink(0xffffff, award_pulse(52));
    assert(seafoam.g > seafoam.b && seafoam.b > seafoam.r && seafoam.g >= .70f);
    const auto highlight = award_ink(0xffffff, award_pulse(2));
    assert(highlight.g > seafoam.g * 1.35f && highlight.g <= 1.f);
    assert(award_ink(0x000000, 1.f).g == 0.f);
    assert(award_ink(0x303030, 1.f).g < seafoam.g);
    assert(award_pulse(0) > 0.f && award_pulse(1) > award_pulse(0));
    assert(award_pulse(2) == 1.f && award_pulse(24) == 1.f);
    for (uint32_t age = 3; age < 52; ++age) {
        if (age > 21 && age <= 24) assert(award_pulse(age) > award_pulse(age - 1));
        else assert(award_pulse(age) <= award_pulse(age - 1) && award_pulse(age) >= 0.f);
    }
    assert(award_pulse(14) == 0.f && award_pulse(35) == 0.f && award_pulse(52) == 0.f);
    auto luma = [](terra_point_display::InkRGB ink) { return ink.r*.2126f + ink.g*.7152f + ink.b*.0722f; };
    const auto teal=award_ink(0xffffff,0), peak=award_ink(0xffffff,1);
    const auto steel=terra_point_display::living_ink(0xffffff), lime=terra_point_display::bomb_ink(0xffffff);
    assert(luma(teal) >= .54f && luma(peak) > luma(teal) + .18f && luma(peak) <= 1.f);
    assert(teal.g>teal.b && teal.b>teal.r && peak.g>peak.b);
    assert(luma(steel) >= .64f && steel.b>steel.g && steel.g>steel.r);
    assert(steel.b-teal.b>.25f && steel.r-teal.r>.20f && lime.b<.2f && lime.g>lime.r);
    assert(luma(award_ink(0, 1)) == 0.f && luma(terra_point_display::living_ink(0)) == 0.f);
    using terra_point_display::award_opacity;
    assert(award_opacity(0) == 1.f && award_opacity(36) == 1.f);
    for (uint32_t age = 37; age < 52; ++age)
        assert(award_opacity(age) < award_opacity(age - 1) && award_opacity(age) > 0.f);
    assert(award_opacity(52) == 0.f && award_opacity(100) == 0.f);

    using namespace terra_point_display;
    for (const int width : {352, 160, 100}) {
        const int height = width * 3 / 4;
        AwardBox reserved[4];
        for (unsigned i = 0; i < 4; ++i) {
            // Simultaneous web defeats with wide multiplier labels close to a corner.
            const AwardBox origin{width - 20, height - 8, i % 2 ? 88 : 80, 8};
            const AwardBox box = place_award(origin, width, height, reserved, i);
            const AwardBox repeated = place_award(origin, width, height, reserved, i);
            assert(box.x == repeated.x && box.y == repeated.y);
            assert(box.x >= 0 && box.y >= 0 && box.x + box.w <= width && box.y + box.h <= height);
            for (unsigned j = 0; j < i; ++j) assert(award_overlap(box, reserved[j], 2) == 0);
            reserved[i] = box;
        }
        assert(reserved[0].y == height - 8);
    }
    const AwardBox close[] = {{60, 40, 88, 8}, {53, 32, 88, 8}};
    const auto nearby = place_award({55, 40, 88, 8}, 352, 224, close, 2);
    assert(nearby.x == 55 && nearby.y == 50); // Prefer 10px displacement to a distant side.
    const auto saturated = place_award({30, 10, 88, 8}, 40, 8, close, 2);
    assert(saturated.x == 0 && saturated.y == 0); // Impossible fit, bounded and clipped.
    const AwardBox head{120,60,24,8};
    const auto first_live = place_living_award(head,352,224,nullptr,0);
    assert(first_live && first_live->x == 120 && first_live->y == 60);
    const auto neighbor = place_living_award({122,61,24,8},352,224,&*first_live,1);
    assert(neighbor && !award_overlap(*neighbor,*first_live,1));
    const int dx = neighbor->x - 122, dy = neighbor->y - 61;
    const AwardBox moved_head{128,65,24,8};
    const auto moved = place_living_award({130,66,24,8},352,224,&moved_head,1,dx,dy);
    assert(moved && moved->x == neighbor->x+8 && moved->y == neighbor->y+5);
    const auto displaced = place_living_award({200,100,24,8},352,224,&moved_head,1,dx,dy);
    assert(displaced && displaced->x == 200+dx && displaced->y == 100+dy);
    // Stage 5 can expose multiple guns on the same scanline near a corner.
    for (auto origin : {AwardBox{0,0,24,8}, AwardBox{328,216,24,8}, AwardBox{164,100,24,8},
                        AwardBox{0,0,18,4}, AwardBox{328,212,24,12}, AwardBox{164,100,18,4}}) {
        AwardBox guns[48];
        for (unsigned n=0; n<48; ++n) {
            auto wanted = origin;
            if (n == 0 && origin.h != 8) {
                wanted.w = origin.h == 4 ? 44 : 68;
                wanted.h = 14;
            }
            const auto placed = place_living_award(wanted,352,224,guns,n);
            assert(placed && placed->x >= 0 && placed->y >= 0);
            assert(placed->x+placed->w <= 352 && placed->y+placed->h <= 224);
            for (unsigned j=0; j<n; ++j) assert(!award_overlap(*placed,guns[j],1));
            guns[n] = *placed;
        }
    }
    const AwardBox occupied_tiny{0,0,24,8};
    assert(!place_living_award({0,0,24,8},24,8,&occupied_tiny,1));
    assert(!place_living_award({0,0,25,8},24,8,nullptr,0));
    const auto edge = place_living_award({-4,50,24,8},24,40,nullptr,0);
    assert(edge && edge->x == 0 && edge->y == 32);
    for (const auto& glyph : terra_point_display::fallback) {
        unsigned ink = 0;
        for (const auto row : glyph) ink |= row;
        assert(ink);
    }
    // The native playfield, not the physical window, owns the edge.
    constexpr int w = 352, h = 224, label_w = 64;
    auto edge_box = [&](ProjectedPoint p) { return place_defeat(p, w, h, label_w, nullptr, 0).value(); };
    const auto outside_left = edge_box({-60, 40}), outside_right = edge_box({390, 40});
    const auto outside_top = edge_box({175, -5}), outside_bottom = edge_box({175, 290});
    assert(outside_left.x == 3 && outside_left.y == 36);
    assert(outside_right.x + outside_right.w == 349 && outside_right.y == 36);
    assert(outside_top.x == 143 && outside_top.y == 3);
    assert(outside_bottom.x == 143 && outside_bottom.y + outside_bottom.h == 221);
    assert(edge_box({-2, -2}).x == 3 && edge_box({-2, -2}).y == 3);
    assert(edge_box({400, -2}).x == 285 && edge_box({400, -2}).y == 3);
    assert(edge_box({-1, 330}).x == 3 && edge_box({-1, 330}).y == 213);
    assert(edge_box({999999, 999999}).x == 285 && edge_box({999999, 999999}).y == 213);
    assert(edge_box({352, 100}).x == 285);  // Exact right boundary is outside.
    assert(edge_box({100, 100}).x == 68 && edge_box({100, 100}).y == 96); // Original placement.
    const auto clustered = place_defeat({-43, 40}, w, h, label_w, &outside_left, 1).value();
    assert(clustered.x == outside_left.x && !award_overlap(outside_left, clustered, 2));
    const auto same_corner = edge_box({-8, -8});
    const auto another_corner = place_defeat({-8, -8}, w, h, label_w, &same_corner, 1).value();
    assert((another_corner.x == 3 || another_corner.y == 3) && !award_overlap(same_corner, another_corner, 2));
    assert(!place_defeat({-8, 45}, label_w-1, h, label_w, nullptr, 0));
    assert(!place_defeat({-INFINITY, 45}, w, h, label_w, nullptr, 0));
    using World = std::array<int32_t, 3>;
    const World camera{0, 0, 32*65536}, front{0, 0, 0}, behind{0, 0, 33*65536};
    assert(project_point(front, camera, w, h, 16*65536)->inside(w, h));
    assert(!project_point(behind, camera, w, h, 16*65536));
    assert(!project_point(World{100, 100, 24*65536}, camera, w, h, 16*65536));
    assert(!project_point(World{100, 100, 16*65536+1}, camera, w, h, 16*65536));
    assert(project_point(World{100, 100, 16*65536}, camera, w, h, 16*65536));
    assert(!project_point(World{INT32_MIN, INT32_MAX, INT32_MIN}, World{INT32_MAX, INT32_MIN, 0},
                          w, h, 16*65536)->inside(w, h)); // No signed overflow at extreme boundaries.
}
