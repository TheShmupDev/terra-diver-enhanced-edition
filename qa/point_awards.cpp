#include "../src/point_awards.h"
#include <cassert>
#include <cstdio>
#include <vector>

uint8_t g_wram_h[0x100000], g_wram_l[0x100000];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
void sh2_watch_store(uint32_t, uint32_t, int) { assert(false); }
uint32_t sh2_io_read(uint32_t, int) { assert(false); return 0; }
void sh2_io_write(uint32_t, uint32_t, int) { assert(false); }

static SH2Module module{};
int sh2_active_slots() { return 1; }
const SH2Module* sh2_active_slot(int i) { return i == 0 ? &module : nullptr; }

void verify(const terra_collision::Layout& l, uint32_t crc, uint32_t callback, uint32_t site) {
    using namespace terra_points;
    static_assert(native_factor(0)==Factor{1,1} && native_factor(0x82)==Factor{1,2});
    static_assert(native_factor(0x84)==Factor{1,4});
    static_assert(native_factor(0x101)==Factor{1,1} && native_factor(0x102)==Factor{2,1});
    static_assert(native_factor(0x103)==Factor{3,1} && native_factor(0x104)==Factor{4,1});
    static_assert(native_factor(0x17d)==Factor{125,1});
    static_assert(native_factor(0x81)==Factor{} && native_factor(0x1050)==Factor{});
    clear();
    configure(false, false);
    module = {"stage", 0x060e0000u, 0x10000u, crc, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 456);
    const auto actor = l.enemy_pool;
    st8(actor, 1);
    st8(actor + 0x91, 0x22);
    st16(actor + 0x92, 10);
    st32(actor + 4, callback);
    st32(actor + 0x34, uint32_t(-65536));
    st32(actor + 0x38, 2*65536u);
    st32(actor + 0x3c, 3*65536u);
    assert(value_for(crc, callback)->value == 5000);
    assert(value_for(crc, 0) == nullptr);
    SH2Context ctx{};
    ctx.r[4] = l.arcade ? 0x060bda30 : 0x060c55b4;
    ctx.r[13] = actor;
    ctx.r[15] = 0x060ffee0;
    st32(ctx.r[15] + 4, site);
    assert(!before_store(ctx, l).total_address);
    configure(true, true);
    std::vector<Mark> visits;
    auto record = [&](const auto& value) { visits.push_back(value); };
    live_enemies(l, record);
    assert(visits.size()==1 && visits[0].points==5000 && visits[0].serial==0 &&
           visits[0].world[0]==-65536 && visits[0].world[1]==2*65536 && visits[0].world[2]==3*65536);
    st16(actor + 0x92, 0); // Native lethal path; retired actor is not a live label.
    visits.clear();
    live_enemies(l, record);
    assert(visits.empty());
    st32(ctx.r[4], 36512);
    // Exact score-store before/after contract: a larger native award than
    // the 5000 base (web multiplier), checked without affecting rank or score.
    ctx.r[12] = 20000;
    ctx.r[14] = 0x104;
    auto before = before_store(ctx, l);
    assert(before.total_address == ctx.r[4] && before.original==36512);
    st32(ctx.r[4], 36512+20000);
    after_store(before,l);
    after_store(before,l);
    awards(l,record);
    assert(visits.size()==1 && visits[0].points==20000 && visits[0].tick==456 &&
           visits[0].serial!=0 && visits[0].owner==actor &&
           visits[0].multiplier_numerator==4 && visits[0].multiplier_denominator==1);
    assert(ld32(ctx.r[4])==56512);
    // A same-update pickup can change the aggregate player score between
    // two genuine deaths. Independent owner addresses preserve both events,
    // with neither score delta inheriting the unrelated +100 pickup.
    st32(ctx.r[4], 56612);
    ctx.r[13] = actor + actor_size;
    st8(ctx.r[13], 1);
    st32(ctx.r[13] + 0x34, 8*65536);
    ctx.r[12] = 2500;
    ctx.r[14] = 0x84;
    before = before_store(ctx,l);
    st32(ctx.r[4], 59112);
    after_store(before,l);
    visits.clear();
    awards(l,record);
    assert(visits.size()==2 && visits[0].points==20000 && visits[1].points==2500 &&
           visits[0].owner==actor && visits[1].owner==ctx.r[13] &&
           visits[0].tick==visits[1].tick && visits[1].world[0]==8*65536 &&
           visits[1].multiplier_numerator==1 && visits[1].multiplier_denominator==4);
    ctx.r[13] = actor;
    ++ctx.r[13]; // Interior pointer does not identify a separately owned actor.
    assert(!before_store(ctx,l).total_address);
    --ctx.r[13];
    st32(ctx.r[15]+4, 0x06026252); // Separate hit tick must never be eligible.
    assert(!before_store(ctx,l).total_address);
    st32(ctx.r[15]+4, site);
    st32(l.tick, 457);
    visits.clear();
    ctx.r[12] = 0; ctx.r[14] = 0x82;
    before = before_store(ctx,l);
    after_store(before,l);
    awards(l,record);
    assert(visits.size()==3 && visits[2].points==0 && visits[2].serial>visits[1].serial &&
           visits[2].multiplier_numerator==1 && visits[2].multiplier_denominator==2);
    st32(l.tick,458);
    ctx.r[12] = 4321; ctx.r[14] = 0x82;
    before = before_store(ctx,l);
    st32(ctx.r[4],60000);
    after_store(before,l);
    visits.clear();
    awards(l,record);
    assert(visits.size()==4 && visits[3].points==888 && !visits[3].multiplier_denominator);
    // Timeline rewind and then stage exit must never show stale awards.
    st32(l.tick,43);
    visits.clear();
    awards(l,record);
    assert(visits.empty());
    st16(l.scene,0);
    awards(l,record);
    assert(visits.empty());
    std::printf("%s verified actor lookup, actual award, dedup/zero/exclusions and rewind\n",
                l.arcade ? "Arcade":"Saturn");
}

int main() {
    verify(terra_collision::arcade, 0xb9b4ddc3, 0x060e3e00, 0x060e401e);
    verify(terra_collision::saturn, 0x19a54d2e, 0x060e3ea8, 0x060e40c6);
}
