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
    const auto tick = [](uint64_t i) { return i * 1'000'000'000ull / 60; };
    Sample data;
    uint32_t update = 50;
    uint64_t field = 0;
    data.observe(true, update, tick(field));
    auto advance = [&](unsigned fields, unsigned fields_per_update) {
        for (unsigned i = 1; i <= fields; ++i) {
            if (fields_per_update && i % fields_per_update == 0) ++update;
            data.observe(true, update, tick(++field));
        }
    };
    advance(1, 1);
    assert(data.ready && data.rate == 60);
    advance(7, 1);
    advance(2, 2);
    assert(data.rate == 53); // One long interval among eight, not a jump to 30.
    advance(14, 2);
    assert(data.rate == 30);
    advance(1, 0);
    assert(data.rate == 30);
    advance(3, 0);
    assert(data.rate == 27); // Eight updates in at least 18 fields during a stall.
    advance(1, 1);
    assert(data.rate == 25); // The delayed update completed after five fields.
    advance(8, 1);
    assert(data.rate == 60);
    update += 2; // Two updates observed together across two fields.
    field += 2;
    data.observe(true, update, tick(field));
    assert(data.rate == 60);

    update = 5; // Practice Retry rewound the combat counter.
    data.observe(true, update, tick(++field));
    assert(!data.ready);
    advance(1, 1);
    assert(data.ready && data.rate == 60);
    data.observe(false, update, tick(++field));
    assert(!data.ready);
    data.observe(true, update, tick(++field));
    assert(!data.ready);
    advance(1, 1);
    assert(data.ready && data.rate == 60);
    field += 240; // A suspended window must not contribute stale samples.
    data.observe(true, update, tick(field));
    assert(!data.ready);

    // Alternating early and late frames cancel out once the window fills.
    Sample jitter;
    for (uint32_t i = 0; i <= 60; ++i) {
        jitter.observe(true, i + 1, tick(i) + (i % 2) * 2'000'000);
        if (i >= 8) assert(jitter.rate == 60);
    }
    jitter.observe(true, 62, tick(59));
    assert(!jitter.ready); // Host clock went backwards.

    // Original combat can advance every third field on a healthy host.
    using namespace std::chrono;
    const auto base = steady_clock::time_point{} + seconds(7);
    const auto due = [&](uint64_t i) { return base + nanoseconds(tick(i)); };
    Sample slow;
    for (uint64_t i = 0; i <= 120; ++i) {
        slow.observe(true, 50 + uint32_t(i / 3), tick(i));
        slow.warning.observe(true, due(i), due(i));
        if (i >= 3) assert(slow.ready && slow.rate == 20 && !slow.warning.on_draw(due(i)));
    }

    // Reaching the field deadline early or exactly on time is healthy.
    DeadlineWarning warning;
    warning.observe(true, due(1), due(1) - milliseconds(2));
    warning.observe(true, due(2), due(2));
    assert(!warning.on_draw(due(2)));
    warning.observe(true, due(3), due(3) + nanoseconds(1));
    assert(warning.on_draw(due(3)));
    warning.observe(true, due(4), due(4));
    assert(warning.on_draw(due(3) + milliseconds(349)));
    assert(!warning.on_draw(due(3) + milliseconds(350)));

    // A skipped presentation cannot consume a warning. Further misses extend it.
    warning.observe(true, due(30), due(30) + milliseconds(5));
    warning.observe(true, due(55), due(55));
    assert(warning.on_draw(due(55)));
    warning.observe(true, due(65), due(65) + milliseconds(1));
    assert(warning.on_draw(due(65)));
    assert(warning.on_draw(due(80)));
    warning.observe(false, due(81), due(81));
    assert(!warning.on_draw(due(81)));
}
