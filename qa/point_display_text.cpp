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
    check(5000, false, 1, 2, "5000");
    check(0, false, 0, 0, "0");
    check(5000, true, 1, 2, "+5000 (1/2)");
    check(2500, true, 1, 4, "+2500 (1/4)");
    check(10000, true, 1, 1, "+10000 (1)");
    check(20000, true, 2, 1, "+20000 (2)");
    check(30000, true, 3, 1, "+30000 (3)");
    check(40000, true, 4, 1, "+40000 (4)");
    check(0, true, 1, 2, "+0 (1/2)");
    check(1250, true, 0, 0, "+1250");
    check(1250, true, 3, 0, "+1250");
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
    for (const auto& glyph : terra_point_display::fallback) {
        unsigned ink = 0;
        for (const auto row : glyph) ink |= row;
        assert(ink);
    }
}
