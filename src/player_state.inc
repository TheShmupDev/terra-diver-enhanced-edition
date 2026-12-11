// Included by the machine serializer, which owns dump(), load() and the
// master-loop unwind. The desktop menu and the headless QA agent queue the
// same operations. Only the translated combat dispatch boundary can capture.
#include "player_state.h"
#include "stv/enhanced.h"
#include "practise_setup.h"
#include "host.h"
#include "combat_timing.h"
#include "replay.h"
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#ifdef _WIN32
#include <share.h>
#else
#include <sys/file.h>
#endif

void agent_state_restored();

namespace player_state {
namespace fs = std::filesystem;
static std::vector<uint8_t> checkpoint, disk_state;
static int selected_slot;
static uint64_t requested_at;
static bool assisted, loading_previous;

bool protect_scores() { return practising || assisted || practise::phase == practise::Phase::Waiting; }

bool available() {
    return g_cfg.sync < 0 && !g_cfg.realtime && terra_replay::mode != terra_replay::Mode::Play;
}

static bool finish_run_for_practise() {
    using namespace terra_replay;
    if (mode != Mode::Record) return true;
    if (score_queue.empty()) {
        try {
            tape.fields = uint32_t(std::max<uint64_t>(1, sat_vblanks()));
            finish_recording();
        } catch (const std::exception&) {
            host_notify("Could not save replay", "Recording continues. Check available space.");
            return false;
        }
        host_notify("Replay saved", "Practise is not recorded.");
    } else {
        queue_score(uint32_t(sat_vblanks()));
        host_notify("Online scoring paused", "Restart the game for another ranked session.");
    }
    mode = Mode::Off;
    return true;
}

bool can_capture() {
#ifdef TERRA_STATE_ARCADE
    return ld16(0x0608da80) == 0x0602;
#else
    const auto scene = ld16(0x0608ffb8);
    return scene == 0x0602 || scene == 0x0702;
#endif
}

static const char* edition() {
#ifdef TERRA_STATE_ARCADE
    return enhanced::active ? "enhanced" : oubu_variant ? "stv-oubu" : "stv";
#else
    return oubu_variant ? "saturn-oubu" : "saturn";
#endif
}

static fs::path slot_path(int slot, bool previous = false) {
    fs::path folder;
    auto save = terra_replay::local_save.empty() ? fs::u8path(g_cfg.save) : terra_replay::local_save;
    if (!save.empty() && save != "-") {
        folder = save;
        folder += ".states";
    } else {
        const auto root = sat_data_dir();
        if (root.empty()) return {};
        folder = fs::u8path(root) / "TerraDiver" / "states";
    }
    return folder / edition() / ("slot-" + std::to_string(slot) + (previous ? ".previous.tds" : ".tds"));
}

bool slots_available() {
    return available() && (practise::phase == practise::Phase::Off || practise::phase == practise::Phase::Playing);
}

static void notice(const std::string& title, const char* detail = "") {
    sat_note("%s %s", title.c_str(), detail);
    if (!g_cfg.headless) host_notify(title.c_str(), detail);
}

static std::string signature() {
    // Native device layouts belong to this schema and ABI. Keep the edition
    // inside the file as well so moving or renaming a slot cannot mix ROMs.
    std::string profile = edition();
#ifdef TERRA_STATE_ARCADE
    // A snapshot can contain projectile pointers into the mounted disc data,
    // the resident soundtrack table and stock beyond the cabinet's limit.
    if (enhanced::active || enhanced::saturn_music || enhanced::saturn_bullets) {
        for (bool flag : {enhanced::single_step, enhanced::cap_bonus, enhanced::extend_stock,
                          enhanced::saturn_music, enhanced::saturn_bullets})
            profile += flag ? '1' : '0';
    }
#else
    if (enhanced::extend_stock) profile += "-bomb-fixes";
#endif
    return std::string("TDSTATE/1/") + profile + "/" + std::to_string(sizeof(size_t)) +
           "/" + std::to_string(sizeof(long)) + "\n";
}

// The first optional SATSTATE part gives the slot picker a small, fixed-size
// preview. Older slots start with the machine part and still load normally.
struct TrainingPoint {
    uint32_t stage, update, rank, no_slowdown, fast_combat;
};
static_assert(sizeof(TrainingPoint) == 5 * sizeof(uint32_t));

std::string slot_description(int slot, bool previous) {
    const auto path = slot_path(slot, previous);
    std::error_code error;
    if (!fs::is_regular_file(path, error)) return {};
    std::ifstream in(path, std::ios::binary);
    const auto tag = signature();
    std::string actual(tag.size(), '\0');
    if (!in.read(actual.data(), actual.size()) || actual != tag) return "Incompatible slot";
    in.seekg(sizeof(uint32_t) + sizeof kMagic + sizeof kVersion, std::ios::cur);
    char name[9]{};
    uint64_t size{};
    TrainingPoint point{};
    if (!in.read(name, sizeof name) || std::memcmp(name, "\x08training", sizeof name) != 0 ||
        !in.read(reinterpret_cast<char*>(&size), sizeof size) || size != sizeof point ||
        !in.read(reinterpret_cast<char*>(&point), sizeof point) || point.stage < 1 || point.stage > 6)
        return "Occupied";
    return "Stage " + std::to_string(point.stage) + "  /  Update " + std::to_string(point.update) +
           "  /  Rank " + std::to_string(point.rank);
}

static bool write_slot(const std::vector<uint8_t>& bytes) {
    auto path = slot_path(selected_slot);
    if (path.empty()) return false;
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec) return false;
    // Serialise publishers across game processes. The OS releases the lock
    // if a game exits mid-save. Other slots and readers remain available.
    auto lock_path = path;
    lock_path += ".lock";
#ifdef _WIN32
    FILE* file = _wfsopen(lock_path.c_str(), L"ab", _SH_DENYRW);
#else
    FILE* file = std::fopen(lock_path.c_str(), "ab");
#endif
    std::unique_ptr<FILE, decltype(&std::fclose)> lock(file, std::fclose);
    if (!lock) return false;
#ifndef _WIN32
    if (flock(fileno(file), LOCK_EX | LOCK_NB) != 0) return false;
#endif
    auto temp = path;
    temp += "." + std::to_string(std::random_device{}()) + ".tmp";
    std::ofstream out(temp, std::ios::binary);
    const auto crc = sh2_crc32(bytes.data(), bytes.size());
    out << signature();
    out.write(reinterpret_cast<const char*>(&crc), sizeof crc);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    out.close();
    if (out && fs::exists(path, ec)) {
        auto backup_temp = temp;
        backup_temp += ".previous";
        // Slots are immutable after publication. A hard link keeps recovery
        // cheap and a copy supports volumes without hard links.
        fs::create_hard_link(path, backup_temp, ec);
        if (ec) fs::copy_file(path, backup_temp, fs::copy_options::none, ec);
        if (!ec) fs::rename(backup_temp, slot_path(selected_slot, true), ec);
        // POSIX rename can succeed without unlinking the source when both
        // names already point to the same inode (retry after an interruption).
        std::error_code ignored;
        fs::remove(backup_temp, ignored);
    }
    if (out && !ec) fs::rename(temp, path, ec);
    if (out && !ec) return true;
    fs::remove(temp, ec);
    return false;
}

static bool read_slot(bool previous) {
    std::ifstream in(slot_path(selected_slot, previous), std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    const auto tag = signature();
    const auto prefix = std::streamoff(tag.size() + sizeof(uint32_t));
    if (size <= prefix || size > 64 * 1024 * 1024) return false;
    in.seekg(0);
    std::string actual(tag.size(), '\0');
    uint32_t crc;
    if (!in.read(actual.data(), actual.size()) || actual != tag ||
        !in.read(reinterpret_cast<char*>(&crc), sizeof crc)) return false;
    disk_state.resize(size - prefix);
    return in.read(reinterpret_cast<char*>(disk_state.data()), disk_state.size()) &&
           crc == sh2_crc32(disk_state.data(), disk_state.size());
}

static void capture_here() {
    if (sat_in_interrupt() || !player_slave_parked() || !can_capture()) return;
    capture = nullptr;
    pending = Action::None;
    serializing = true;
    std::vector<uint8_t> bytes;
    dump(bytes);
    if (write_slot(bytes)) notice("Saved to slot " + std::to_string(selected_slot));
    else notice("Could not save state", "Check free space, write access and other open games.");
    serializing = false;
}

}
#include "practise.inc"
namespace player_state {

// Optional for older and ordinary slots. Only a disk load can replace the
// active setup, so retrying never undoes a live change to After clear.
static std::optional<practise::Options> loaded_setup;
static void practise_state(State& s) {
    if (s.loading) {
        s.pos = s.data.size();
        if (!restoring || pending != Action::Load || s.data.empty() || s.data.size() > 64) return;
        practise::Options setup;
        if (practise::decode(std::string(s.data.begin(), s.data.end()), setup) && setup.valid() &&
            (setup.ship != 4 || roster::enabled)) loaded_setup = setup;
    } else if (serializing && (practise::phase == practise::Phase::Playing ||
                               terra_replay::mode == terra_replay::Mode::Record)) {
        auto setup = practising ? practise::options : practise::current_setup();
        if (practising && !practise::at_checkpoint_stage()) {
            setup.stage = int(ld32(practise::stage_index)) + 1;
            setup.boss = false;
        }
        if (!setup.ship) setup.ship = practise::current_ship();
        const auto text = practise::encode(setup);
        s.data.assign(text.begin(), text.end());
    }
}

static void training_state(State& s) {
    if (s.loading && s.data.empty()) return;
    if (!s.loading && !serializing) return;
    TrainingPoint point{};
    if (!s.loading) point = {ld32(practise::stage_index) + 1, ld32(practise::tick), ld32(practise::rank),
                             terra_timing::no_slowdown, terra_timing::fast_combat};
    s(point);
    if (s.loading && restoring) {
        terra_timing::no_slowdown = point.no_slowdown != 0;
        terra_timing::fast_combat = point.fast_combat != 0;
    }
}

static bool request_state(Action action, int slot, bool previous) {
    if (!slots_available() || pending != Action::None || slot < 0 || slot >= slot_count) return false;
    // Capturing a point leaves the input recording intact. Reject rewinds
    // before reading either slot or changing the current ranked credit.
    if (action != Action::Save && terra_replay::mode != terra_replay::Mode::Off) {
        notice("Load disabled", "Live run is being recorded.");
        return false;
    }
    if (action == Action::Retry && practise::phase != practise::Phase::Playing) return false;
    selected_slot = slot;
    if (action == Action::Load && !read_slot(previous)) {
        notice("Could not load slot " + std::to_string(slot), "The slot is empty, damaged or incompatible.");
        return false;
    }
    if (action == Action::Save) {
        if (!can_capture()) {
            notice("Start a stage first", "You can capture a point during gameplay.");
            return false;
        }
        capture = capture_here;
    }
    if (action == Action::Retry) capture = nullptr;
    if (action == Action::Load) loaded_setup.reset();
    requested_at = sat_vblanks();
    pending = action;
    loading_previous = previous;
    return true;
}

bool request(Action action, int slot) { return request_state(action, slot, false); }
bool load_previous(int slot) { return request_state(Action::Load, slot, true); }

static void poll() {
    if (practise::phase == practise::Phase::Playing && practise::options.repeat && pending == Action::None &&
        !practise::at_checkpoint_stage())
        request(Action::Retry);
    if (practise::phase == practise::Phase::Waiting && sat_vblanks() - practise::load_field > 5400) {
        practise::cancel_wait();
        notice("Practise could not start", "Open Practise at the title or during a stage to try again.");
    }
    const bool seeking = practise::phase == practise::Phase::SeekingBoss;
    if (practise::preparing() && pending == Action::None &&
        ((seeking && !can_capture()) || sat_vblanks() - practise::load_field > (seeking ? 3600u : 1800u))) {
        notice(seeking ? "Boss entrance could not be reached" : "Stage could not be loaded");
        if (seeking) practise::protect_ships(false);
        else st8(practise::spawn_bombs, practise::regular_spawn_bombs);
        capture = nullptr;
        checkpoint.clear();
        practising = false;
        assisted = true;
        practise::phase = practise::Phase::Off;
    }
    if (pending == Action::None) return;
    if (!capture && !sat_in_interrupt()) {
        restoring = true;
        // Legacy snapshots predate the optional speed part.
        terra_timing::fast_combat = terra_timing::no_slowdown;
        g_going_back = pending == Action::Load ? &disk_state : &checkpoint;
        throw StateRewind{};
    }
    if (sat_vblanks() - requested_at > 180) {
        pending = Action::None;
        capture = nullptr;
        notice("State unavailable here", "Try again during gameplay.");
    }
}

uint32_t resume_game() {
    const char* loaded = loading_previous ? "Loaded previous save in slot " : "Loaded slot ";
    if (practise::changing_stage) {
        practise::changing_stage = false;
        practise::phase = practise::Phase::Waiting;
        practise::load_field = sat_vblanks();
        capture = practise::begin_stage;
    } else if (pending == Action::Retry) {
        // Rapid retries should never stack a queue of notices over the playfield.
        sat_note("Practise section restarted");
    } else if (loaded_setup && can_capture()) {
        checkpoint = std::move(disk_state);
        practising = true;
        practise::checkpoint_stage = ld32(practise::stage_index);
        practise::options = *loaded_setup;
        practise::saved_point = true;
        practise::phase = practise::Phase::Playing;
        notice(loaded + std::to_string(selected_slot), "Retry returns to this point.");
    } else {
        practising = false;
        practise::phase = practise::Phase::Off;
        checkpoint.clear();
        assisted = true;
        disk_state.clear();
        notice(loaded + std::to_string(selected_slot), "High scores are kept for this session only.");
    }
    // Both translated dispatchers originally entered from outside combat.
    // Recreate their outer timing scope before they latch their instruction
    // mode, then reinstate the saved inner timing at the first loop boundary.
    static bool saved_active, saved_fast;
    static void (*after_reentry)();
    saved_active = terra_timing::combat_active;
    saved_fast = terra_timing::fast_combat;
    terra_timing::combat_active = terra_timing::fast_combat = false;
    after_reentry = capture;
    capture = [] {
        terra_timing::combat_active = saved_active;
        terra_timing::fast_combat = saved_fast;
        capture = after_reentry;
        if (capture) capture();
    };
    pending = Action::None;
    restoring = false;
    resume_scene = resume_combat = true;
    agent_state_restored();
    host_restored();
#ifdef TERRA_STATE_ARCADE
    return 0x06005b2c;
#else
    return 0x06007a84;
#endif
}
}
