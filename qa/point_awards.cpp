#include "../src/point_awards.h"
#include "../src/desktop/point_display.h"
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

static void verify_resident(const terra_collision::Layout& l, uint32_t routine, uint32_t pc, uint32_t value = 1000) {
    using namespace terra_points;
    clear();
    // Any active stage: these actors run in the resident image, not this overlay.
    module = {"different-stage", 0x060e0000u, 0x10000u, 0x11111111, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 900);
    const auto actor = l.enemy_pool;
    const auto next = actor + actor_size;
    auto spawn = [&](uint32_t a) {
        st8(a, 0xe7);
        st8(a + 0x91, 0x22);
        st16(a + 0x92, 50);
        st32(a + 4, routine);
        st32(a + 0x34, 9 * 65536);
    };
    spawn(actor);
    spawn(next);
    configure(true, true);
    assert(!value_for(module.crc, routine));
    assert(!resident_value_for(!l.arcade, routine));
    assert(resident_value_for(l.arcade, routine)->value == value);
    std::vector<Mark> seen;
    auto take = [&](const auto& m) { if (m.owner==actor || m.owner==next) seen.push_back(m); };
    live_enemies(l,take);
    assert(seen.size()==2 && seen[0].points==value && seen[0].world[0]==9*65536);
    st32(actor+0x34,6*65536);
    seen.clear();
    live_enemies(l,take);
    assert(seen.size()==2 && seen[0].world[0]==6*65536);
    st16(actor+0x92,0);
    st16(next+0x92,0);
    SH2Context ctx{};
    const uint32_t score = ctx.r[4] = l.arcade ? 0x060bda30 : 0x060c55b4;
    ctx.r[13]=actor;
    ctx.r[15]=0x060ffee0;
    ctx.r[14]=0x103; // Actual native x3 web award tag.
    const uint32_t total=value*3;
    ctx.r[12]=total;
    st32(ctx.r[15]+4,pc-2);
    assert(!before_store(ctx,l).total_address);
    st32(ctx.r[15]+4,pc);
    st32(actor+4,routine-2); // A different actor at the same store is not classified.
    assert(!before_store(ctx,l).total_address);
    st32(actor+4,routine);
    st32(score,500);
    const auto before=before_store(ctx,l);
    assert(before.mark.owner==actor && before.mark.world[0]==6*65536);
    st32(score,500+total);
    after_store(before,l);
    ctx.r[13]=next; // Independent targets can score in one web release/update.
    const auto other=before_store(ctx,l);
    st32(score,500+2*total);
    after_store(other,l);
    after_store(other,l);
    seen.clear();
    awards(l,take);
    assert(seen.size()==2 && seen[0].points==total && seen[1].points==total &&
           seen[0].multiplier_numerator==3 && seen[1].multiplier_numerator==3);
    seen.clear();
    live_enemies(l,take);
    assert(seen.empty());
    st8(actor,0); st8(next,0);
}

static void verify_tank_phase(const terra_collision::Layout& l, uint32_t crc, uint32_t callback, uint32_t lethal, uint32_t base = 3000) {
    using namespace terra_points;
    clear();
    module = {"stage", 0x060e0000u, 0x10000u, crc, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 1250);
    const auto actor = l.enemy_pool;
    st8(actor, 0xe0);
    st8(actor + 2, 1);
    st8(actor + 0x91, 0x85);
    st16(actor + 0x92, 22);
    st32(actor + 4, callback);
    st32(actor + 0x34, 7 * 65536);
    configure(true,true);
    std::vector<Mark> observed;
    auto visit = [&](const auto& mark) { if (mark.owner == actor) observed.push_back(mark); };
    live_enemies(l, visit);
    assert(observed.size()==1 && observed.front().points==base && observed.front().world[0]==7*65536);
    observed.clear();
    st16(actor + 0x92,0);
    live_enemies(l,visit);
    assert(observed.empty()); // Destroyed hull immediately loses its base label.
    assert(death_site(crc,lethal)); // The normal death popup path stays unchanged.
    st16(actor + 0x92,22);
    for (auto phase : {0,2,4}) {
        st8(actor+2,phase);
        live_enemies(l,visit);
        assert(observed.empty()); // Initialization, first hull transition, and destruction are hidden.
    }
    st8(actor+2,3);
    live_enemies(l,visit);
    if (base==3000) assert(observed.size()==1 && observed.front().points==8000);
    else assert(observed.empty()); // Stage 4 has no scored second form.
    st16(actor+0x92,0);
    observed.clear();
    live_enemies(l,visit);
    assert(observed.empty());
    assert(death_site(crc,l.arcade ? 0x060E4804 : 0x060E48AC)==(base==3000));
    assert(!phase_value_for(crc ^ 1,callback,3));
    assert(!phase_value_for(crc ^ 1,callback,1));
    st8(actor,0);
}

static void verify_exact_boss_phases(const terra_collision::Layout& l,
        uint32_t crc, uint32_t callback, uint8_t actor_type, uint32_t site,
        uint32_t amount, std::initializer_list<unsigned> active_phases) {
    using namespace terra_points;
    clear();
    configure(true, true);
    module = {"tested stage", 0x060e0000u, 0x10000u, crc, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 2400);
    const uint32_t actor = l.enemy_pool;
    const uint32_t alias = actor + actor_size;
    st8(actor,actor_type);
    st8(actor+0x91,0x44);
    st16(actor+0x92,4);
    st32(actor+4,callback);
    st8(alias,actor_type); // A nearby registration is not another scorer.
    st8(alias+0x91,0x44);
    st16(alias+0x92,4);
    st32(alias+4,0);
    st32(alias+8,actor);
    assert(!value_for(crc,callback)); // Never eligible across all states.
    for (unsigned phase=0; phase<=27; ++phase) {
        st8(actor+2,phase);
        st8(alias+2,phase);
        std::vector<Mark> shown;
        live_enemies(l,[&](auto mark){shown.push_back(mark);});
        bool expected=std::find(active_phases.begin(), active_phases.end(), phase)!=active_phases.end();
        assert(shown.size()==unsigned(expected));
        if(expected) assert(shown[0].owner==actor && shown[0].points==amount);
    }
    st8(actor+2,*active_phases.begin());
    st8(actor+0x91,0);
    live_enemies(l,[](auto){assert(false);});
    st8(actor+0x91,0x44);
    st16(actor+0x92,0);
    live_enemies(l,[](auto){assert(false);});
    st8(alias,0);
    SH2Context ctx{};
    ctx.r[4] = l.arcade ? 0x060bda30 : 0x060c55b4;
    ctx.r[13] = actor;
    ctx.r[15] = 0x060ffee0;
    st32(ctx.r[15]+4,site+2);
    assert(!before_store(ctx,l).total_address);
    st32(ctx.r[15]+4,site);
    st32(ctx.r[4],1000);
    ctx.r[12]=amount/4; ctx.r[14]=0x84;
    clear(); // Exactly one scorer can emit despite repeated same-update observation.
    auto before=before_store(ctx,l);
    assert(before.total_address==ctx.r[4] && before.mark.owner==actor);
    assert(ld32(ctx.r[4])==1000);
    st32(ctx.r[4],1000+amount/4);
    after_store(before,l);
    after_store(before,l);
    unsigned count=0;
    awards(l,[&](const auto& m){
        assert(m.owner==actor && m.points==amount/4 &&
               m.multiplier_numerator==1 && m.multiplier_denominator==4);
        ++count;
    });
    assert(count==1 && ld32(ctx.r[4])==1000+amount/4);
    module.crc^=1;
    assert(!before_store(ctx,l).total_address);
    st8(actor,0);
}

static void verify_stage3_negative_and_read_only(const terra_collision::Layout& l,
        uint32_t crc, uint32_t callback, uint32_t pc) {
    using namespace terra_points;
    clear();
    configure(true,true);
    module={"stage 3",0x060E0000,0x10000,crc,nullptr,0,nullptr,nullptr};
    st16(l.scene,0x0602);
    st32(l.tick,8088);
    const auto actor=l.enemy_pool, linked=actor+actor_size;
    st8(actor,0x7e);
    st8(actor+2,3);
    st8(actor+0x91,0x44);
    st16(actor+0x92,1);
    st32(actor+4,callback);
    st32(actor+8,linked);
    st8(linked,0x7e);
    st8(linked+2,13);
    st8(linked+0x91,0x44);
    st16(linked+0x92,13);
    st32(linked+4,callback); // Even same callback cannot make phase 13 its own live label.
    std::vector<uint8_t> before_ram(std::begin(g_wram_h),std::end(g_wram_h));
    unsigned seen=0;
    live_enemies(l,[&](const auto& m){ assert(m.owner==actor && m.points==100000); ++seen; });
    assert(seen==1 && std::memcmp(g_wram_h,before_ram.data(),before_ram.size())==0);

    SH2Context ctx{};
    ctx.r[4]=l.arcade ? 0x060bda30 : 0x060c55b4;
    ctx.r[13]=actor;
    ctx.r[8]=linked;
    ctx.r[14]=0x84;
    ctx.r[12]=0;
    ctx.r[15]=0x060ffee0;
    st32(ctx.r[15]+4,pc);
    st32(ctx.r[4],10000);
    before_ram.assign(std::begin(g_wram_h),std::end(g_wram_h));
    const auto before=before_store(ctx,l);
    assert(before.total_address==ctx.r[4] && before.mark.owner==actor);
    after_store(before,l); // No native positive write; diagnostic trace only.
    unsigned zero=0;
    awards(l,[&](const auto& m){
        assert(m.owner==actor && !terra_point_display::has_visible_points(m.points)); ++zero; });
    assert(zero==1 && std::memcmp(g_wram_h,before_ram.data(),before_ram.size())==0);
    assert(ctx.r[8]==linked && ctx.r[13]==actor && ctx.r[14]==0x84 && ctx.r[12]==0);
    st32(ctx.r[15]+4,pc+2);
    assert(!before_store(ctx,l).total_address);
    st8(actor,0); st8(linked,0);
}

static void verify_stage5_green(const terra_collision::Layout& l, uint32_t crc, uint32_t routine,
                                uint32_t previous_pc, uint32_t new_pc, uint32_t flags) {
    using namespace terra_points;
    clear();
    module = {"stage5", 0x060e0000u, 0x10000u, crc, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 1250);
    const auto actor = l.enemy_pool;
    st8(actor, 218);
    st8(actor+0x91, 0xc5);
    st16(actor+0x92, 38);
    st32(actor+4, routine);
    configure(true, true);
    for (uint8_t phase : {0,1,2,3,4,5}) {
        st8(actor+2, phase);
        unsigned seen = 0;
        live_enemies(l, [&](const auto& mark) {
            if (mark.owner != actor) return;
            assert(mark.points == 3000 && mark.serial == 0);
            ++seen;
        });
        assert(seen == unsigned(phase >= 1 && phase <= 4));
    }
    assert(!phase_value_for(crc ^ 1, routine, 4));
    assert(death_site(crc, previous_pc) && !death_site(crc, new_pc));
    SH2Context ctx{};
    ctx.r[4] = l.arcade ? 0x060bda30 : 0x060c55b4;
    ctx.r[13] = actor;
    ctx.r[15] = 0x060ffee0;
    ctx.r[12] = 6000;
    ctx.r[14] = 0x102;
    st32(ctx.r[4], 18170);
    st16(actor+0x92, 0);
    st32(ctx.r[15]+4, new_pc);
    st16(flags, 0x0800);
    assert(!before_store(ctx,l).total_address); // Wrong phase must not select same return PC.
    for (uint8_t phase : {1,2,4}) {
        st8(actor+2, phase);
        assert(before_store(ctx,l).total_address == ctx.r[4]);
    }
    st16(flags, 0x0a00);
    assert(!before_store(ctx,l).total_address); // Force-clear path not verified as ordinary death.
    st16(flags, 0x0800);
    st32(actor+4, routine-2);
    assert(!before_store(ctx,l).total_address); // Wrong owner, even with correct return PC.
    st32(actor+4, routine);
    module.crc ^= 1;
    assert(!before_store(ctx,l).total_address);
    module.crc ^= 1;
    const auto before = before_store(ctx,l);
    assert(before.total_address == ctx.r[4] && before.native_amount == 6000);
    st32(ctx.r[4], 24170);
    after_store(before,l);
    unsigned seen = 0;
    awards(l, [&](const auto& m) {
        assert(m.owner == actor && m.points == 6000 && m.multiplier_numerator == 2 &&
               m.multiplier_denominator == 1);
        ++seen;
    });
    assert(seen == 1);
    st8(actor,0);
}

static void verify_stage5_red(const terra_collision::Layout& l, uint32_t crc, uint32_t routine,
                              uint32_t lethal, uint32_t beam, uint32_t successor) {
    using namespace terra_points;
    clear();
    module = {"stage5", 0x060e0000u, 0x10000u, crc, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 6030);
    configure(true, true);
    const uint32_t owner = l.enemy_pool, mirror = owner + actor_size;
    const auto slot = [&](uint32_t at, uint8_t type, uint8_t phase, uint32_t callback) {
        st8(at, type); st8(at+2, phase); st8(at+0x91,0xc5); st16(at+0x92, 189);
        st32(at+4, callback);
    };
    slot(owner,118,4,routine); slot(mirror,118,4,routine);
    slot(mirror+actor_size,117,4,routine);
    slot(mirror+2*actor_size,118,4,successor);
    for (uint8_t phase : {0,1,2,3,4,5,6,7,8}) {
        st8(owner+2,phase);
        unsigned seen = 0;
        live_enemies(l,[&](const auto& mark) {
            assert((mark.owner == owner || mark.owner == mirror) && mark.points == 80000);
            ++seen;
        });
        assert(seen == unsigned(1+(phase>=1 && phase<=6)));
    }
    SH2Context c{};
    c.r[4] = l.arcade ? 0x060bda30 : 0x060c55b4;
    c.r[13] = owner;
    c.r[15] = 0x060ffee0;
    c.r[12] = l.arcade ? 80000 : 40000;
    c.r[14] = l.arcade ? 0 : 0x82;
    st8(owner+2,4);
    st16(owner+0x92,0);
    st32(c.r[4],10910);
    st32(c.r[15]+4,beam);
    assert(!before_store(c,l).total_address); // Beam emission is not a score.
    st32(c.r[15]+4,lethal);
    st8(owner+2,5);
    assert(!before_store(c,l).total_address);
    st8(owner+2,4);
    st32(owner+4,successor);
    assert(!before_store(c,l).total_address);
    st32(owner+4,routine);
    st8(owner,117);
    assert(!before_store(c,l).total_address);
    st8(owner,118);
    module.crc ^= 1;
    assert(!before_store(c,l).total_address);
    module.crc ^= 1;
    const auto before = before_store(c,l);
    assert(before.total_address == c.r[4]);
    st32(c.r[4],10910+c.r[12]);
    after_store(before,l);
    unsigned seen = 0;
    awards(l,[&](const auto& award){
        assert(award.owner==owner && award.points==c.r[12] && award.multiplier_numerator==1 &&
               award.multiplier_denominator==(l.arcade ? 1 : 2));
        ++seen;
    });
    assert(seen==1);
    for (unsigned i=0;i<4;++i) st8(owner+i*actor_size,0);
}

static void verify_living_roster(const terra_collision::Layout& l) {
    using namespace terra_points;
    const auto a = l.enemy_pool;
    const bool arcade = l.arcade;
    module = {"stage", 0x060e0000u, 0x10000u, arcade ? 0xBE6F0372u : 0x02ACB667u, nullptr, 0, nullptr, nullptr};
    st16(l.scene, 0x0602);
    st32(l.tick, 100);
    auto spawn = [&](unsigned i, uint32_t routine, uint8_t type, uint8_t phase, uint8_t mask = 2) {
        const auto p = a + i * actor_size;
        st8(p, type); st8(p+2, phase); st32(p+4, routine);
        st8(p+0x91, mask); st16(p+0x92, 100); st16(p+0x94, 200); st32(p+0x34, i * 65536);
    };
    auto check = [&](std::initializer_list<uint32_t> expected) {
        unsigned n = 0;
        live_enemies(l, [&](const Mark& m) {
            assert(n < expected.size() && m.points == expected.begin()[n]);
            assert(m.owner == a + n * actor_size && m.world[0] == n * 65536);
            ++n;
        });
        assert(n == expected.size());
    };
    // The shared body, two small guns and the central hull are distinct slots.
    spawn(0,arcade ? 0x060E0A7C : 0x060E0AA0,0x78,3);
    spawn(1,arcade ? 0x060E0D3A : 0x060E0D5E,0x77,8);
    spawn(2,arcade ? 0x060E18C6 : 0x060E18EA,0x75,4);
    spawn(3,arcade ? 0x060E2244 : 0x060E2268,0x71,1);
    spawn(4,arcade ? 0x060E2244 : 0x060E2268,0x71,1);
    spawn(5,arcade ? 0x060E394C : 0x060E39CC,0x7D,6);
    spawn(6,arcade ? 0x060E3DF0 : 0x060E3E70,0x7C,2);
    spawn(7,arcade ? 0x060E446C : 0x060E44EC,0x7B,3);
    spawn(8,arcade ? 0x060E4D1C : 0x060E4D9C,0x7A,15);
    spawn(9,arcade ? 0x06030538 : 0x06033CDC,0x98,1);
    spawn(10,arcade ? 0x060E29D8 : 0x060E29FC,0x70,5); // controller, no independent score
    configure(false,false);
    check({});
    unsigned meters = 0;
    SH2Context ctx{};
    auto query = [&](unsigned slot) {
        ctx.r[4] = a + slot * actor_size;
        terra_collision::capture(ctx, l, terra_collision::Probe::Table);
    };
    query(8);
    query(9);
    live_enemies(l, [&](const LiveMark& mark) {
        assert(!mark.points && mark.health.current == 100 && mark.health.maximum == 200);
        assert(mark.owner == a + meters * actor_size && mark.health.main == (meters == 8));
        ++meters;
    }, true);
    assert(meters == 9); // Neither the ordinary enemy nor the carrier owns a bar.
    for (bool boss : {false, true}) {
        meters = 0;
        live_enemies(l, [&](const LiveMark& mark) {
            assert(mark.owner == a + meters * actor_size && mark.health.main == (meters == 8));
            assert(mark.health.maximum == (meters == 9 ? 100 : 200));
            ++meters;
        }, boss, true);
        assert(meters == 10); // One bar per owner with either combination.
    }
    configure(true,false);
    check({20000,30000,40000,5000,5000,50000,20000,50000,100000,40000});
    for (unsigned i=0; i<=10; ++i) st8(a+i*actor_size,0);
    // The paired Stage 5 targets occupy the next task pool. Phase 2
    // detaches the target and stops testing for damage, even at full HP.
    const auto pair = arcade ? 0x060E1E1A : 0x060E1E3E;
    spawn(enemy_slots,pair,0x73,1);
    spawn(enemy_slots+1,pair,0x73,2);
    query(enemy_slots+1);
    check({});
    meters = 0;
    live_enemies(l, [&](const LiveMark& mark) {
        assert(mark.owner == a + enemy_slots * actor_size && !mark.health.main);
        assert(mark.health.current == 100 && mark.health.maximum == 200);
        ++meters;
    }, true, true);
    assert(meters == 1);
    st8(a+enemy_slots*actor_size,0);
    st8(a+(enemy_slots+1)*actor_size,0);
    auto forms = [&](uint32_t crc, uint32_t cb, uint8_t type, uint8_t first, uint8_t second,
                     uint32_t low, uint32_t high) {
        module.crc = crc;
        spawn(0,cb,type,first); check({low});
        st16(a+0x92,0); check({});
        spawn(0,cb,type,second-1); check({});
        spawn(0,cb,type,second); check({high});
        module.crc ^= 1; check({});
        st8(a,0);
    };
    forms(arcade?0xBE6F0372:0x02ACB667,arcade?0x060E5AF0:0x060E5BB0,0xC9,1,3,2000,20000);
    forms(arcade?0x4078C009:0xDF21DBF1,arcade?0x060E9D6C:0x060E9F54,0xF1,1,3,30000,50000);
    forms(arcade?0xB9B4DDC3:0x19A54D2E,arcade?0x060E29B0:0x060E2A54,0xDE,2,6,5000,10000);
    module.crc = arcade ? 0xCF49732D : 0xEAC5BF0F;
    spawn(0,arcade ? 0x060E2F68 : 0x060E3020,0x99,1,0);
    for (unsigned i=1; i<=4; ++i) {
        spawn(i,arcade ? 0x060E35A0 : 0x060E3658,0x99,1);
        st32(a+i*actor_size+8,a);
        query(i);
    }
    check({50000});
    // Each hit area mirrors one owner's current HP, but retains its own
    // initial contribution. The owner's own +94 is unrelated.
    meters = 0;
    live_enemies(l, [&](const LiveMark& mark) {
        assert(mark.owner == a && mark.points == 50000 && !mark.health.main);
        assert(mark.health.current == 100 && mark.health.maximum == 800);
        ++meters;
    }, false, true);
    assert(meters == 1);
    st16(a+0x92,0); check({});
    for (unsigned i=0; i<=4; ++i) st8(a+i*actor_size,0);

    configure(false,false);
    auto core = [&](int current, int maximum) {
        unsigned count = 0;
        live_enemies(l, [&](const LiveMark& mark) {
            assert(mark.owner == a && mark.health.main && !mark.points);
            assert(mark.health.current == current && mark.health.maximum == maximum);
            ++count;
        }, true);
        assert(count == (current ? 1u : 0u));
    };
    module.crc = arcade ? 0xD83EF92E : 0x4A932D6D;
    spawn(0,arcade ? 0x060E2480 : 0x060E2508,0x7f,8);
    core(100,200);
    st8(a+2,18); st16(a+0x92,1); // Destruction animation keeps a dummy HP.
    core(0,0);
    module.crc = arcade ? 0x4078C009 : 0xDF21DBF1;
    spawn(0,arcade ? 0x060E4F38 : 0x060E5110,0x76,6);
    core(100,200);
    st8(a+2,9); st16(a+0x92,67); st16(a+0x94,100);
    core(67,100); // New core phase or a save loaded partway through it.
    st16(a+0x92,0); core(0,0);
    st16(a+0x92,67); st8(a+0x91,0); core(0,0);
    st8(a+0x91,2); module.crc ^= 1; core(0,0);
    st8(a,0);
}

static void verify_enemy_health(const terra_collision::Layout& l) {
    using namespace terra_points;
    using terra_collision::Probe;
    clear();
    configure(false, false);
    module.crc = l.arcade ? 0xB9B4DDC3u : 0x19A54D2Eu;
    st16(l.scene, 0x0602);
    st32(l.tick, 30);
    SH2Context ctx{};
    // A damageable task outside the scoring pool. Its +94 is stale.
    const auto actor = ctx.r[4] = l.enemy_pool + (enemy_slots + 5) * actor_size;
    st8(actor, 0xdb); st8(actor+2, 1); st32(actor+4, 0x06047acc);
    st8(actor+0x91, 0x45); st16(actor+0x92, 8); st16(actor+0x94, 97);
    auto expect = [&](int maximum) {
        int n = 0;
        live_enemies(l, [&](const LiveMark& mark) {
            assert(mark.owner == actor && !mark.points && !mark.health.main);
            assert(mark.health.maximum == maximum && mark.health.current == ld16(actor+0x92));
            ++n;
        }, false, true);
        assert(n == (maximum ? 1 : 0));
    };
    ctx.r[6] = 1;
    terra_collision::capture(ctx, l, Probe::Table);
    expect(0); // Contact-only actor.
    ctx.r[6] = 0;
    terra_collision::capture(ctx, l, Probe::Table);
    st16(actor+0x92, 3);
    configure(false, true);
    live_enemies(l, [](auto) { assert(false); }, true);
    expect(8);
    ctx.r[6] = 1;
    for (unsigned t=31; t<=35; ++t) {
        st32(l.tick, t);
        terra_collision::capture(ctx, l, Probe::Table);
        expect(8); // Hit flash keeps the original denominator.
    }
    st32(l.tick, 37); expect(0);
    st16(actor+0x92, 2);
    terra_collision::capture(ctx, l, Probe::Width);
    expect(0);
    ctx.pr = l.arcade ? 0x060247e6 : 0x060279ee;
    terra_collision::capture(ctx, l, Probe::Width);
    expect(2);
    st32(actor+4, 0x0602fa5c); expect(0);
    st16(actor+0x92, 1);
    terra_collision::capture(ctx, l, Probe::Width);
    expect(1);
    st8(actor+0x91, 0); expect(0);
    st8(actor+0x91, 2); st16(actor+0x92, 0); expect(0);
    st16(actor+0x92, 1); st32(l.tick, 22); expect(0);
    terra_collision::capture(ctx, l, Probe::Width);
    expect(1);
    clear(); expect(0);
    st8(actor, 0);
    configure(false, false);
}

int main() {
    verify_living_roster(terra_collision::arcade);
    verify_living_roster(terra_collision::saturn);
    verify_enemy_health(terra_collision::arcade);
    verify_enemy_health(terra_collision::saturn);
    verify_stage5_red(terra_collision::arcade, 0xBE6F0372, 0x060E1364, 0x060E1634, 0x060E15AA, 0x060E16B6);
    verify_stage5_red(terra_collision::saturn, 0x02ACB667, 0x060E1388, 0x060E1658, 0x060E15CE, 0x060E16DA);
    verify_exact_boss_phases(terra_collision::arcade,0x4078C009,0x060E20F0,0x7a,0x060E2542,100000,{1,2,3,4});
    verify_exact_boss_phases(terra_collision::saturn,0xDF21DBF1,0x060E2268,0x7a,0x060E26BA,100000,{1,2,3,4});
    verify_exact_boss_phases(terra_collision::arcade,0x3DB79ABF,0x060E2C28,0x7e,0x060E2F9A,100000,{1,2,3});
    verify_exact_boss_phases(terra_collision::saturn,0x96EDBAEB,0x060E2CE6,0x7e,0x060E3066,100000,{1,2,3});
    verify_stage3_negative_and_read_only(terra_collision::arcade,0x3DB79ABF,0x060E2C28,0x060E2F9A);
    verify_stage3_negative_and_read_only(terra_collision::saturn,0x96EDBAEB,0x060E2CE6,0x060E3066);
    verify_exact_boss_phases(terra_collision::arcade,0xB9B4DDC3,0x060E16A8,0x50,0x060E2776,50000,{14,15,16,17,18,19,20,21,22,23,24});
    verify_exact_boss_phases(terra_collision::saturn,0x19A54D2E,0x060E1718,0x50,0x060E2806,50000,{14,15,16,17,18,19,20,21,22,23,24});
    verify_exact_boss_phases(terra_collision::arcade,0xCF49732D,0x060E0EC0,0x99,0x060E15C4,10000,{1,2,3,4,5,6,7,8,9,10,11,12,13,14});
    verify_exact_boss_phases(terra_collision::saturn,0xEAC5BF0F,0x060E0F6C,0x99,0x060E1670,10000,{1,2,3,4,5,6,7,8,9,10,11,12,13,14});
    verify_stage5_green(terra_collision::arcade, 0xBE6F0372, 0x060E7454, 0x060E788E, 0x060E7CA8, 0x060BD9A0);
    verify_stage5_green(terra_collision::saturn, 0x02ACB667, 0x060E7534, 0x060E796E, 0x060E7D88, 0x060C5524);
    verify(terra_collision::arcade, 0xb9b4ddc3, 0x060e3e00, 0x060e401e);
    verify(terra_collision::saturn, 0x19a54d2e, 0x060e3ea8, 0x060e40c6);
    verify_resident(terra_collision::arcade, 0x06029580, 0x0602984e, 10000);
    verify_tank_phase(terra_collision::arcade, 0xB9B4DDC3, 0x060E4190, 0x060E4586);
    verify_tank_phase(terra_collision::saturn, 0x19A54D2E, 0x060E4238, 0x060E462E);
    verify_tank_phase(terra_collision::arcade, 0xD83EF92E, 0x060E3530, 0x060E3890, 20000);
    verify_tank_phase(terra_collision::saturn, 0x4A932D6D, 0x060E35F8, 0x060E3958, 20000);
    verify_resident(terra_collision::arcade, 0x0602a104, 0x0602ac64);
    verify_resident(terra_collision::arcade, 0x060387e8, 0x06038a14);
    verify_resident(terra_collision::arcade, 0x060398d0, 0x06039cb4);
    verify_resident(terra_collision::saturn, 0x0602ca10, 0x0602ccde, 10000);
    verify_resident(terra_collision::saturn, 0x0602d5e8, 0x0602e148);
    verify_resident(terra_collision::saturn, 0x0603c2b4, 0x0603c4e0);
    verify_resident(terra_collision::saturn, 0x0603d39c, 0x0603d780);
    std::puts("Both editions: verified resident values, moving and independent web-award ownership.");
}
