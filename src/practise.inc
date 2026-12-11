// Included in the machine serializer. The combat loop invokes the two setup
// callbacks at the same stack-safe boundary used for player save states.
#include "oubu_roster.h"

namespace practise {
using namespace player_state;
#ifdef TERRA_STATE_ARCADE
static constexpr uint32_t scene = 0x0608da80, stage_index = 0x0608db98, rank = 0x0608dba4;
static constexpr uint32_t tick = 0x060bd9a8, spawn_bombs = 0x0608dbdf;
static constexpr uint32_t power = 0x060bd9f2, spare_lives = 0x060bda28, bombs = 0x060bda2a;
static constexpr uint32_t tasks = 0x0607b9c0, update_objects = 0x06012094;
#else
static constexpr uint32_t scene = 0x0608ffb8, stage_index = 0x06090114, rank = 0x06090120;
static constexpr uint32_t tick = 0x060c552c, spawn_bombs = 0x06090143;
static constexpr uint32_t power = 0x060c5572, spare_lives = 0x060c55ac, bombs = 0x060c55ae;
static constexpr uint32_t tasks = 0x0607def8, update_objects = 0x06013e60;
#endif
static bool changing_stage;
static uint64_t load_field;
static uint8_t regular_spawn_bombs;
static uint32_t checkpoint_stage;

bool at_checkpoint_stage() {
    return phase == Phase::Playing && can_capture() && ld32(stage_index) == checkpoint_stage;
}

int current_ship() {
    const int port = ld8(roster::cursors()) ? 0 : 1;
    return roster::pilot(port) ? 4 : ld8(roster::cursors() + port);
}

// A ranked save can become a practise checkpoint once the recording ends.
// These values seed the setup screen. Retry restores the exact machine state.
static Options current_setup() {
    Options setup;
    const unsigned port = ld8(roster::cursors()) ? 0 : 1;
    setup.stage = int(ld32(stage_index)) + 1;
    setup.ship = current_ship();
    setup.rank = std::min(ld32(rank), 255u);
    setup.power = std::min(ld8(power + port), 5u);
    setup.lives = std::min(ld8(spare_lives + port) + 1, 10u);
    const unsigned reserve = enhanced::extend_stock ? enhanced::reserve[port] : 0;
    setup.bombs = std::min(ld8(bombs + port) + reserve, unsigned(max_bombs()));
    return setup;
}

float boss_progress() {
    if (phase != Phase::SeekingBoss) return 0;
    // The briefing time varies slightly with frame timing and midbosses.
    constexpr unsigned entrance_updates[] = {4500, 5800, 8750, 7300, 6480, 19000};
    return std::min(.99f, float(ld32(tick)) / entrance_updates[options.stage - 1]);
}

// Use the guest's title, pilot confirmation and briefing transitions.
uint16_t start_buttons() {
    if (phase != Phase::Waiting || practising) return 0;
    const auto id = ld8(scene);
    if (sat_vblanks() % 32 >= 8) return 0;
    if (roster::selecting() && options.ship) {
        const unsigned cursor = ld8(roster::cursors());
        if (!cursor) return 0;
        const unsigned desired = unsigned(options.ship);
        const unsigned other = roster::pilot(1) ? 4u : ld8(roster::cursors() + 1);
        // Co-op excludes the other pilot on this screen. The stage loader
        // swaps seats below when the selected ship is already occupied.
        return (roster::pilot(0) ? 4u : cursor) == desired || other == desired ? B_A : B_RIGHT;
    }
    if (id == 4) return B_A;
#ifdef TERRA_STATE_ARCADE
    if (id == 14) return B_X;
    if (id == 2) return B_START;
#else
    if (id == 8 || id == 16) return B_B; // Leave the original Training or Options screen.
    if (id == 14 || id == 15) return B_START;
    if (id == 2) {
        if (ld8(scene + 1) == 3) {
            st8(0x06094f68, 0); // Launch on the Saturn title carousel.
            return B_A;
        }
        return B_START;
    }
#endif
    return 0;
}

static void equip_players() {
    if (enhanced::extend_stock) enhanced::reserve = {};
    for (unsigned player = 0; player < 2; ++player) {
        if (!ld8(power + 4 + player)) continue;  // No pilot selected at this port.
        st8(power + player, options.power);
        st8(bombs + player, std::min(options.bombs, 9));
        if (enhanced::extend_stock) enhanced::reserve[player] = std::max(0, options.bombs - 9);
        st8(spare_lives + player, options.lives - 1);
    }
}

static void capture_section() {
    equip_players();
    // The guest combines a base, an accumulated adjustment and a power
    // contribution. Seed that calculation so rank can evolve during play.
    st32(rank - 4, options.rank);
    st32(rank + 8, 0);
    st32(rank + 16, 0);
    st32(rank, options.rank);
    serializing = true;
    dump(checkpoint);
    serializing = false;
    checkpoint_stage = ld32(stage_index);
    saved_point = false;
    phase = Phase::Playing;
    capture = nullptr;
    sat_note("Practising stage %d%s", options.stage, options.boss ? " boss" : "");
}

static void protect_ships(bool protect) {
    for (unsigned player = 0; player < 2; ++player) {
        if (!ld8(power + 4 + player)) continue;
        const auto ship = tasks + 192 * (14 + player);
        // Keep the ship alive while advancing to the encounter. Clear any
        // pending collision before handing back control at the boss entrance.
        st8(ship + 0x9a, protect ? 2 : 0);
        st16(ship + 0x7e, 0);
    }
}

static bool streaming_stage_art() {
#ifndef TERRA_STATE_ARCADE
    // Rev A allocates both asynchronous disc readers in slots 7–13.
    // Let them finish before the stage loader changes the disc directory.
    for (unsigned slot = 7; slot < 14; ++slot) {
        const auto task = tasks + slot * 192;
        const auto callback = ld32(task + 4);
        if (ld8(task) && (callback == 0x060135c4 || callback == 0x060136b0)) return true;
    }
#endif
    return false;
}

static void seek_boss() {
    if (sat_in_interrupt() || !player_slave_parked() || !can_capture()) return;
    if (boss_announced) {
        protect_ships(false);
        capture_section();
        return;
    }

    // Both guests call their object update several times per draw in their
    // own fast-forward path. Run bounded batches up to the boss briefing,
    // leaving the outer loop to service video, disc, audio and host input.
    // The opening palette and scrolling layers initialise on displayed fields.
    // Give them the first three seconds of stage time at the normal cadence.
    protect_ships(true);
    if (ld32(tick) <= 180) return;
    const auto saved = g_master;
    terra_timing::CombatLoop timing;
    timing.select(g_master, false);
    terra_timing::fast_combat = true;
    for (int i = 0; i < 64; ++i) {
        if (phase != Phase::SeekingBoss || boss_announced || !can_capture() || streaming_stage_art()) break;
        protect_ships(true);
        sh2_call(g_master, update_objects);
    }
    const int budget = g_master.budget;
    g_master = saved;
    g_master.budget = budget;
    if (phase == Phase::SeekingBoss) protect_ships(true);
}

static void stage_ready() {
    if (!can_capture() || sat_in_interrupt() || !player_slave_parked()) return;
    if (ld32(stage_index) != unsigned(options.stage - 1) || ld32(tick) < 2) return;
    st8(spawn_bombs, regular_spawn_bombs);
    if (options.boss) {
        load_field = sat_vblanks();
        boss_announced = false;
        phase = Phase::SeekingBoss;
        capture = seek_boss;
        seek_boss();
    } else capture_section();
}

static void begin_stage() {
    if (!can_capture() || sat_in_interrupt() || !player_slave_parked()) return;
    if (streaming_stage_art()) return;
    practising = true;
    phase = Phase::Loading;
    load_field = sat_vblanks();
    capture = stage_ready;
    // The stage loader reads both pilot slots to initialise weapons and art.
    // Preserve an active second pilot, swapping seats if their ships coincide.
    if (options.ship) {
        const unsigned port = ld8(roster::cursors()) ? 0 : 1;
        const auto cursor = roster::cursors() + port;
        const auto other = roster::cursors() + (port ^ 1);
        if ((roster::pilot(port ^ 1) ? 4 : int(ld8(other))) == options.ship) {
            st8(other, ld8(cursor));
            roster::fourth[port ^ 1] = roster::fourth[port];
        }
        st8(cursor, options.ship == 4 ? 2 : options.ship);
        roster::fourth[port] = options.ship == 4;
    }
    regular_spawn_bombs = ld8(spawn_bombs);
    st8(spawn_bombs, std::min(options.bombs, 9));
    equip_players();
    st8(scene, 6);  // Normal combat rules also apply when entered from Saturn Training.
    st32(stage_index, options.stage - 1);
    st8(scene + 1, 1); // The same load-and-initialise phase used between campaign stages.
}

bool start(Options selected) {
    if (!available() || !selected.valid() || (selected.ship == 4 && !roster::enabled) || pending != Action::None || preparing())
        return false;
    if (practising && phase != Phase::Waiting) {
        // Re-enter from a live ship even when the current attempt has ended.
        changing_stage = request(Action::Retry);
        if (!changing_stage) return false;
    } else {
        if (!finish_run_for_practise()) return false;
        phase = Phase::Waiting;
        load_field = sat_vblanks();
        capture = begin_stage;
    }
    options = selected;
    return true;
}

void cancel_wait() {
    if (phase == Phase::Waiting) {
        phase = practising ? Phase::Playing : Phase::Off;
        capture = nullptr;
    }
}
}
