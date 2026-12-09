#include "../src/pickup_points.h"
#include <cassert>
#include <cstdio>
#include <vector>

uint8_t g_wram_h[0x100000], g_wram_l[0x100000];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
void sh2_watch_store(uint32_t, uint32_t, int) { assert(false); }
uint32_t sh2_io_read(uint32_t, int) { assert(false); return 0; }
void sh2_io_write(uint32_t, uint32_t, int) { assert(false); }

static void verify(const terra_collision::Layout& layout) {
    using namespace terra_pickup_points;
    const auto q = rules_for(layout.arcade);
    st16(layout.scene, 0x0602);
    st32(layout.tick, 123);
    constexpr unsigned bombs[] = {1000, 2000, 4000, 8000, 16000, 32000, 655371};
    for (unsigned i=0; i<std::size(bombs); ++i) st32(q.bomb_table+4*i,bombs[i]);
    st16(q.score_flags,0);
    // A power-up (kind 0 or 1) and extra life (kind 2) are not bomb labels,
    // even when scores would be credited by the original pickup routine.
    for (unsigned kind : {0u, 1u, 2u}) assert(!predict(q,kind,0));
    st8(q.bombs,6);
    st8(q.bomb_tier,6);
    assert(predict(q,3,0)==0u);
    st8(q.bombs,7);
    enhanced::cap_bonus=false;
    assert(predict(q,3,0)==655371u);
    enhanced::cap_bonus=true;
    assert(predict(q,3,0)==32000u);
    st8(q.bomb_tier,0);
    assert(predict(q,3,0)==1000u);
    enhanced::single_step=false; // Post-award skip has no effect on the current amount.
    assert(predict(q,3,0)==1000u);
    enhanced::single_step=true;
    assert(predict(q,3,0)==1000u);
    st8(q.bomb_tier,127);
    enhanced::cap_bonus=false;
    assert(!predict(q,3,0));
    assert(!predict(q,2,0));
    st8(q.bomb_tier,0);
    st16(q.score_flags,0x80);
    assert(predict(q,3,0)==0u);
    st16(q.score_flags,0);

    auto item = [&](uint32_t a, unsigned kind, unsigned state, uint32_t callback) {
        st8(a, 0x0b); st8(a+2,state); st16(a+0x70,kind); st32(a+4,callback); st32(a+0x34,65536);
    };
    item(q.pool,3,1,q.item_callback);
    item(q.pool+0xc0,3,1,q.item_callback);
    item(q.pool+0x180,3,2,q.item_callback);
    item(q.pool+0x240,3,1,0x06001234);
    item(q.pool+0x300,0,1,q.item_callback);
    item(q.pool+0x3c0,1,1,q.item_callback);
    item(q.pool+0x480,2,1,q.item_callback);
    const auto p=q.pool+14*0xc0;
    st8(p, 0x0c); st8(p+0x91,0xa5); st16(p+0x70,0);
    std::vector<Mark> found;
    const auto add=[&](auto m) { found.push_back(m); };
    configure(false);
    visible(layout,add);
    assert(found.empty());
    configure(true);
    visible(layout,add);
    assert(found.size()==2 && found[0].owner==q.pool && found[1].owner==q.pool+0xc0);
    assert(found.size()==2 && found[0].points==1000 && found[1].points==1000 && found[0].world[0]==65536);
    // Existing actors stay visible while stock and tier change elsewhere.
    st8(q.bomb_tier,6);
    found.clear();
    visible(layout,add);
    assert(found.size()==2 && found[0].points==655371 && found[1].points==655371);
    st8(q.bombs,6);
    found.clear();
    visible(layout,add);
    assert(found.empty());
    st8(q.bombs,7);
    st8(q.bomb_tier,0);
    st8(p+0xc0, 0x0c); st8(p+0xc0+0x91,0xa5); st16(p+0xc0+0x70,1);
    st8(q.bombs+1,6);
    found.clear();
    visible(layout,add);
    assert(found.empty()); // Same item different award by collector: no guess.
    st8(p+0x91,0);
    visible(layout,add);
    assert(found.empty()); // P2 can collect, but a genuine zero is hidden.
    st8(q.bombs+1,7);
    visible(layout,add);
    assert(found.size()==2 && found[0].points==1000 && found[1].points==1000); // P2 alone can still show a nonzero award.
    configure(false);
    std::puts(layout.arcade ? "Arcade prediction passed" : "Saturn prediction passed");
}
int main() { verify(terra_collision::arcade); verify(terra_collision::saturn); }
