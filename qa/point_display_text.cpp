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
    for (const auto& glyph : terra_point_display::fallback) {
        unsigned ink = 0;
        for (const auto row : glyph) ink |= row;
        assert(ink);
    }
}
