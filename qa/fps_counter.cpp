#include "../src/desktop/fps_counter.h"
#include "../src/desktop/hud_slots.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
    using namespace terra_fps;
    using terra_rank::Display;
    using enum Position;
    static_assert(configured("") == Off && configured("unsupported") == Off);
    static_assert(configured("top-center") == TopCenter);
    static_assert(visible(BottomLeft, Display::Number, terra_rank::BottomLeft, Off) == Off);
    static_assert(visible(TopCenter, Display::Off, terra_rank::TopCenter, TopCenter) == Off);
    static_assert(visible(BottomRight, Display::Number, terra_rank::BottomLeft, TopCenter) == BottomRight);
    static_assert(visible(BottomLeft, Display::Off, terra_rank::BottomLeft, Off) == BottomLeft);
    static_assert(terra_hud::extend_origin(TopCenter,352,224,48).y == 24);
    static_assert(terra_hud::extend_origin(BottomRight,352,224,48).y == 208);
    Sample data;
    for (unsigned i=0; i<=60; ++i)
        data.observe(true, 50+i, uint64_t(i)*1'000'000'000u/60);
    assert(data.ready && data.rate == 60);
    // Same 60 sampling opportunities; the actual game advances every other one.
    for (unsigned i=61; i<=120; ++i)
        data.observe(true, 110+(i-60)/2, uint64_t(i)*1'000'000'000u/60);
    assert(data.ready && data.rate == 30);
    data.observe(true, 5, 2'100'000'000u); // Save/Practice retry rewinds the guest counter.
    assert(!data.ready);
    for (unsigned i=0; i<=60; ++i)
        data.observe(true, 5+i, 2'100'000'000u + uint64_t(i)*1'000'000'000u/60);
    assert(data.ready && data.rate == 60);
    data.observe(false,65,4'000'000'000u);
    assert(!data.ready);
    data.observe(true,65,8'000'000'000u);
    assert(!data.ready);
    data.observe(true,95,9'000'000'000u);
    assert(data.ready && data.rate == 30);

    // Measured guest-clock progress is 60 fields/second even if we only
    // present 30 pictures and original combat advances every third field.
    Sample slow;
    const auto tick = [](uint64_t i) { return i * 1'000'000'000ull / 60; };
    for (uint64_t i=0; i<=180; ++i) {
        slow.observe(true, 50 + uint32_t(i / 3), tick(i));
        slow.budget.observe(true, tick(i), tick(i));
    }
    assert(slow.ready && slow.rate == 20 && !slow.budget.behind);

    HostBudget budget;
    for (uint64_t i=0; i<=60; ++i) budget.observe(true, tick(i), tick(i));
    // One 600 ms scheduler/presentation hitch cannot make the warning red.
    for (uint64_t i=61; i<=240; ++i) budget.observe(true, tick(i), tick(i) + 600'000'000ull);
    assert(!budget.behind);
    // Actually deliver only 30 emulated fields/second for several seconds.
    for (uint64_t i=1; i<=90; ++i) {
        budget.observe(true, tick(240+i), tick(240+2*i) + 600'000'000ull);
        if (i==31) assert(!budget.behind); // One bad window isn't enough.
    }
    assert(budget.behind);
    for (uint64_t i=1; i<=150; ++i) {
        budget.observe(true, tick(330+i), tick(420+i) + 600'000'000ull);
        if (i==61) assert(budget.behind); // Recovery needs two healthy windows.
    }
    assert(!budget.behind);
    for (uint64_t i=1; i<=90; ++i)
        budget.observe(true, tick(480+i), tick(570+2*i) + 600'000'000ull);
    assert(budget.behind);
    budget.observe(false, tick(570), tick(750) + 600'000'000ull);
    assert(!budget.behind && !budget.initialized);
}
