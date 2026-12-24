// The launcher stores one setting per edition. The guest remains the source of
// truth when a player changes its original Game Assignments/Options setting.
#include "difficulty.h"

namespace terra_difficulty {
static unsigned boot_level, active_level, pending_level;
static bool initialized;
static bool can_persist;

static unsigned guest_level() {
#ifdef TERRA_STV
    return (ld8(0x0608dbe8) >> 5) + 1;
#else
    return unsigned(ld8(0x060901a3)) + 1;
#endif
}

static void select_guest(unsigned level) {
#ifdef TERRA_STV
    // Keep all other Game Assignments bits intact. The cartridge has both
    // the packed operator setting and a live gameplay copy.
    st8(0x0608dbe8, (ld8(0x0608dbe8) & 0x1f) | ((level - 1) << 5));
    st32(0x0608dbb8, level - 1);
#else
    st8(0x060901a3, uint8_t(level - 1));
#endif
}

static bool store(unsigned level) {
    if (!can_persist) return false;
    const auto item = key(roster::arcade);
    const auto old = g_settings.get("game", item);
    g_settings.set("game", item, std::to_string(level));
    if (host_settings_save()) return true;
    g_settings.set("game", item, old);
    return false;
}

static void load(const Settings& settings) {
    using namespace terra_replay;
    boot_level = pending_level = 0;
    initialized = false;
    can_persist = !g_cfg.headless && !g_settings_path.empty() && mode != Mode::Play;
    if (mode == Mode::Play) boot_level = tape.difficulty;
    else if (!g_cfg.resume && g_cfg.state_in.empty()) {
        const auto saved = settings.get("game", key(roster::arcade));
        // Arcade's unset legacy path still respects native cabinet assignments.
        boot_level = roster::arcade ? parse(saved) : configured(saved, false);
    }
    active_level = boot_level;
    // Keep the legacy Arcade header convention. New Saturn tapes always
    // record their boot level, including an explicit original Normal (4).
    if (mode == Mode::Record && boot_level && (!roster::arcade || boot_level != native_normal))
        tape.difficulty = uint8_t(boot_level);
}

// Pending changes apply only on restart. During a credit use the same live
// value as observe_score, including native operator changes and restored games.
static unsigned score_level(bool playing) {
    if (!playing) return active_level;
    const auto raw = roster::arcade ? ld32(0x0608dbb8) : ld8(0x060901a3);
    return raw < count ? unsigned(raw + 1) : active_level;
}

static unsigned selected() {
    return pending_level ? pending_level : active_level ? active_level :
        (terra_replay::mode == terra_replay::Mode::Play ? native_normal : application_default(roster::arcade));
}

static void choose(unsigned level) {
    if (!store(level)) {
        host_notify("Could not save difficulty", "Check write access to the settings file.");
        return;
    }
    pending_level = level == active_level ? 0 : level;
}

// Called once per input field, before dispatching the guest's digital controls.
// Neither loading a snapshot nor watching a legacy replay updates preferences.
void poll() {
    using namespace terra_replay;
    if ((mode == Mode::Play && !tape.difficulty) || g_cfg.sync >= 0 ||
        !g_cfg.state_in.empty() || g_cfg.resume ||
        (player_state::protect_scores() && (initialized || practise::phase != practise::Phase::Waiting)))
        return;
#ifdef TERRA_STV
    const auto scene = ld8(0x0608da80);
    // The BIOS clobbers work RAM on startup and when entering cabinet test.
    if (scene == 0 || ld32(0x0608dbb8) >= count) {
        initialized = false;
        return;
    }
    const bool valid = scene == 0x0e || scene == 0x09 || (scene >= 1 && scene <= 7);
    const bool native_options = scene == 0x09;
#else
    const auto scene = ld8(0x0608ffb8);
    const bool valid = scene >= 2 && scene <= 0x10 && guest_level() <= count;
    const bool native_options = scene == 0x10; // Original Saturn Options, not ship select.
#endif
    if (!valid) return;
    if (!initialized) {
        initialized = true;
        if (active_level) {
            if (guest_level() != active_level || (roster::arcade && ld32(0x0608dbb8) + 1 != active_level))
                select_guest(active_level);
        }
        else {
            active_level = static_cast<unsigned>(guest_level());
            // Let existing native saves migrate without restoring a fresh default.
            if (can_persist && mode == Mode::Off) store(active_level);
        }
        return;
    }
    const auto current = guest_level();
    if (!native_options || current > count || current == active_level) return;
    active_level = current;
    if (mode != Mode::Play) {
        pending_level = 0;
        if (can_persist) store(active_level);
    }
#ifdef TERRA_STV
    // The operator menu will commit the packed byte in its normal exit path.
    st32(0x0608dbb8, active_level - 1);
#endif
}
}
