#include "../src/desktop/point_display.h"
#include <cassert>
#include <string_view>

int main() {
    using terra_point_display::point_label;
    char label[28];
    auto check = [&](uint32_t points, bool award, unsigned num, unsigned den, std::string_view expected) {
        assert(point_label(label, sizeof label, points, award, num, den) == int(expected.size()));
        assert(expected == label);
    };
    check(5000, false, 1, 2, "5k");
    check(0, false, 0, 0, "0");
    check(1000, false, 0, 0, "1000");
    check(1001, false, 0, 0, "1.001k");
    check(1020, false, 0, 0, "1.02k");
    check(655371, false, 0, 0, "655.371k");
    check(UINT32_MAX, true, 125, 4, "+4294967.295k (125/4)");
    check(5000, true, 1, 2, "+5k (1/2)");
    check(2500, true, 1, 4, "+2.5k (1/4)");
    check(10000, true, 1, 1, "+10k (1)");
    check(20000, true, 2, 1, "+20k (2)");
    check(30000, true, 3, 1, "+30k (3)");
    check(40000, true, 4, 1, "+40k (4)");
    check(0, true, 1, 2, "+0 (1/2)");
    static_assert(!terra_point_display::has_visible_points(0));
    static_assert(terra_point_display::has_visible_points(1));
    check(1250, true, 0, 0, "+1.25k");
    check(1250, true, 3, 0, "+1.25k");
    using terra_point_display::award_ink;
    using terra_point_display::award_pulse;
    const auto seafoam = award_ink(0xffffff, award_pulse(52));
    assert(seafoam.g > seafoam.b && seafoam.b > seafoam.r && seafoam.r >= .35f);
    const auto highlight = award_ink(0xffffff, award_pulse(3));
    assert(highlight.g > seafoam.g && highlight.g <= 1.f);
    assert(award_ink(0x000000, 1.f).g == 0.f);
    assert(award_ink(0x303030, 1.f).g < seafoam.g);
    assert(award_pulse(0) > 0.f && award_pulse(1) > award_pulse(0));
    for (uint32_t age = 4; age < 52; ++age)
        assert(award_pulse(age) <= award_pulse(age - 1) && award_pulse(age) >= 0.f);
    assert(award_pulse(14) == 0.f && award_pulse(52) == 0.f);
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
    for (const auto& glyph : terra_point_display::fallback) {
        unsigned ink = 0;
        for (const auto row : glyph) ink |= row;
        assert(ink);
    }
}
