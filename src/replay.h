// Portable replays store power-on options and digital pad changes by video field.
// v6 and v7 keep the v5 header and identify the Saturn clock used at recording.
// Integers are little endian. Enhanced (v2), ST-V media (v3), and Saturn fixes (v4) add a rule byte.
#pragma once
#include "saturn_timing.h"
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace terra_replay {
namespace fs = std::filesystem;
constexpr uint32_t max_fields = 6 * 60 * 60 * 60;
struct Pads {
    uint16_t first = 0, second = 0;
    bool connected = false;
    bool operator==(const Pads& p) const {
        return first == p.first && second == p.second && connected == p.connected;
    }
};
struct Change { uint32_t field; Pads pads; };
enum Rule : uint8_t { BonusStep = 1, BonusCap = 2, BombStock = 4, SaturnMusic = 8, SaturnBullets = 16 };
inline constexpr uint8_t saturn_fix_rules = BonusStep | BonusCap | BombStock;
enum ReplayFlag : uint8_t {
    Arcade = 1, LegacyOubu = 2, English = 4, EarlySprites = 8,
    FourShips = 16, NoSlowdown = 32, Enhanced = 64, AssistedInput = 128
};
constexpr auto max_bytes = 16 + 9ull * (max_fields + 1);
struct Tape {
    bool arcade = false, oubu = false, english = false, early = false;
    uint32_t fields = 0;
    std::vector<Change> changes;
    bool four_ships = false, no_slowdown = false, enhanced = false;
    uint8_t rules = 0;
    bool assisted_input = false;
    uint8_t difficulty = 0; // Optional 1–8 level at boot; older tapes use the native default.
    terra_timing::SaturnClock saturn_clock = terra_timing::SaturnClock::Disc;
};
enum class Mode { Off, Record, Play };
inline Mode mode = Mode::Off;
inline Tape tape;
inline fs::path destination;

inline uint32_t checksum(const std::vector<uint8_t>& bytes, size_t count) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < count; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}
inline void append_little_endian(std::vector<uint8_t>& bytes, uint32_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) bytes.push_back(uint8_t(value >> (8 * i)));
}
inline Tape read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("Cannot open the replay file.");
    const auto size = in.tellg();
    if (size < 14 || size > max_bytes)
        throw std::runtime_error("Invalid replay file size.");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size))
        throw std::runtime_error("Could not read the complete replay.");
    if (bytes[0] != 'T' || bytes[1] != 'D' || bytes[2] != 'R' || bytes[3] != 'P')
        throw std::runtime_error("Choose a replay file (.tdr).");
    const auto version = bytes[4];
    if (version < 1 || version > 7) throw std::runtime_error("Unsupported replay file version.");
    const bool with_difficulty = version >= 5, stv_media = version == 3, saturn_fixes = version == 4;
    auto read_little_endian = [&](size_t offset, unsigned width) {
        uint32_t value = 0;
        for (unsigned i = 0; i < width; ++i) value |= uint32_t(bytes[offset + i]) << (8 * i);
        return value;
    };
    const size_t header_size = version == 1 ? 10 : with_difficulty ? 12 : 11;
    const size_t checksum_offset = bytes.size() - 4;
    constexpr size_t change_size = 9;
    if (checksum_offset < header_size || (checksum_offset - header_size) % change_size != 0 ||
        read_little_endian(checksum_offset, 4) != checksum(bytes, checksum_offset))
        throw std::runtime_error("The replay is incomplete or damaged.");

    const auto flags = bytes[5];
    Tape result;
    result.arcade = flags & Arcade;
    if (!result.arcade)
        result.saturn_clock = version < 6 ? terra_timing::SaturnClock::Legacy
                                          : static_cast<terra_timing::SaturnClock>(version);
    result.oubu = flags & LegacyOubu;
    result.english = flags & English;
    result.early = flags & EarlySprites;
    result.four_ships = flags & FourShips;
    result.no_slowdown = flags & NoSlowdown;
    result.enhanced = version == 2 || (with_difficulty && (flags & Enhanced));
    result.assisted_input = flags & AssistedInput;
    result.rules = version == 1 ? 0 : bytes[10];
    result.difficulty = with_difficulty ? bytes[11] : 0;
    result.fields = read_little_endian(6, 4);
    if ((version >= 6 && result.arcade) || bool(flags & Enhanced) != result.enhanced ||
        (result.enhanced && (!result.arcade || result.oubu || result.rules > 31)) ||
        (with_difficulty && (!result.difficulty || result.difficulty > 8 ||
                           (!result.enhanced && result.arcade && (result.rules & ~(SaturnMusic | SaturnBullets))) ||
                           (!result.arcade && result.rules != 0 && result.rules != saturn_fix_rules))) ||
        (stv_media && (!result.arcade || !result.rules || (result.rules & ~(SaturnMusic | SaturnBullets)))) ||
        (saturn_fixes && (result.arcade || result.rules != saturn_fix_rules)) ||
        !result.fields || result.fields > max_fields)
        throw std::runtime_error("Invalid replay options or duration.");
    for (size_t at = header_size; at < checksum_offset; at += change_size) {
        Change change;
        change.field = read_little_endian(at, 4);
        change.pads.first = uint16_t(read_little_endian(at + 4, 2));
        change.pads.second = uint16_t(read_little_endian(at + 6, 2));
        change.pads.connected = bytes[at + 8] != 0;
        if (change.field > result.fields || (!result.changes.empty() && change.field <= result.changes.back().field) ||
            (change.pads.first & 7) || (change.pads.second & 7) || bytes[at + 8] > 1)
            throw std::runtime_error("Invalid controller data in the replay.");
        result.changes.push_back(change);
    }
    return result;
}

inline void write(const fs::path& path, const Tape& run) {
    const auto flags = uint8_t((run.arcade ? Arcade : 0) | (run.oubu ? LegacyOubu : 0) |
                               (run.english ? English : 0) | (run.early ? EarlySprites : 0) |
                               (run.four_ships ? FourShips : 0) | (run.no_slowdown ? NoSlowdown : 0) |
                               (run.enhanced ? Enhanced : 0) | (run.assisted_input ? AssistedInput : 0));
    const auto version = uint8_t(run.difficulty ? (run.arcade ? 5 : uint8_t(run.saturn_clock)) :
                                 run.enhanced ? 2 : run.rules ? (run.arcade ? 3 : 4) : 1);
    std::vector<uint8_t> bytes{'T', 'D', 'R', 'P', version, flags};
    bytes.reserve(16 + 9 * run.changes.size());
    append_little_endian(bytes, run.fields, 4);
    if (version != 1) bytes.push_back(run.rules);
    if (version >= 5) bytes.push_back(run.difficulty);
    for (const auto& change : run.changes) {
        append_little_endian(bytes, change.field, 4);
        append_little_endian(bytes, change.pads.first, 2);
        append_little_endian(bytes, change.pads.second, 2);
        bytes.push_back(change.pads.connected);
    }
    append_little_endian(bytes, checksum(bytes, bytes.size()), 4);
    // Reserve a private staging directory beside the destination. A failed or
    // interrupted export must leave any previous replay at that name playable.
    fs::path staging;
    for (unsigned n = 0;; ++n) {
        staging = path;
        staging += ".tmp-" + std::to_string(n);
        if (fs::create_directory(staging)) break;
        if (n == 100) throw std::runtime_error("Cannot stage the replay export.");
    }
    const auto temp = staging / "recording";
    try {
        std::ofstream out(temp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        out.close();
        if (!out) throw std::runtime_error("Cannot save the replay. Check available space.");
        fs::rename(temp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        fs::remove(staging, ignored);
        throw;
    }
    std::error_code ignored;
    fs::remove(staging, ignored);
}
} // namespace terra_replay

namespace terra_replay {
// Automatic recordings use the same power-on state and input format as manual
// recordings. Each checkpoint is a complete, independently verifiable tape.
inline fs::path score_queue, local_save;
inline uint16_t last_score_scene = 0xffff;
inline uint32_t best_score = 0, queued_score = 0;
inline uint32_t new_local_score = 0;
inline uint8_t best_ship = 0, new_local_ship = 0;
inline uint8_t best_difficulty = 0, new_local_difficulty = 0;
inline uint8_t new_local_rules = 0;
inline bool new_local_arcade = false, new_local_enhanced = false;

// Only automatic queue directories carry a local estimate. Legacy queues and
// imported replay files can still be submitted for playback without one.
inline uint32_t reported_score(const fs::path& replay) {
    const auto name = replay.parent_path().filename().string();
    if (name.compare(0, 6, "score-") != 0) return 0;
    const auto end = name.find('-', 6);
    if (end == name.npos || end == 6 || end > 16) return 0;
    uint64_t points = 0;
    for (size_t i = 6; i < end; ++i) {
        if (name[i] < '0' || name[i] > '9') return 0;
        points = points * 10 + unsigned(name[i] - '0');
    }
    return points <= UINT32_MAX ? uint32_t(points) : 0;
}

inline unsigned reported_ship(const fs::path& replay) {
    const auto name = replay.parent_path().filename().string();
    const auto end = name.find('-', 6);
    if (name.compare(0, 6, "score-") != 0 || end == name.npos || name.compare(end, 5, "-ship") != 0 ||
        end + 6 >= name.size() || name[end + 6] != '-' || name[end + 5] < '1' || name[end + 5] > '4') return 0;
    return unsigned(name[end + 5] - '0');
}

inline unsigned reported_difficulty(const fs::path& replay) {
    const auto name = replay.parent_path().filename().string();
    const auto tag = name.find("-level");
    if (tag == name.npos || name.size() <= tag + 7 || name[tag + 7] != '-') return 0;
    const auto digit = name[tag + 6];
    return digit >= '1' && digit <= '8' ? unsigned(digit - '0') : 0;
}

inline bool valid_game_version(const std::string& value) {
    unsigned dots = 0, digits = 0;
    for (char c : value) {
        if (c >= '0' && c <= '9' && digits < 5) ++digits;
        else if (c == '.' && digits && dots < 2) { ++dots; digits = 0; }
        else return false;
    }
    return dots == 2 && digits;
}

inline std::string recorded_version(const fs::path& replay) {
    const auto name = replay.parent_path().filename().string();
    const auto start = name.find("-v");
    if (start == name.npos) return {};
    const auto end = name.find('-', start + 2);
    const auto version = name.substr(start + 2, end - start - 2);
    return valid_game_version(version) ? version : "";
}

inline bool score_started = false, score_selected = false, score_played = false, scoring_credit = false;

inline void queue_score(uint32_t field, bool on_exit = false) {
    if (score_queue.empty() || best_score <= queued_score || tape.assisted_input) return;
    tape.fields = field;
    const char* version = std::getenv("TERRA_GAME_VERSION");
    const auto version_tag = version && valid_game_version(version) ? std::string("-v") + version : "";
    const auto level = best_difficulty ? best_difficulty : tape.difficulty;
    const auto level_tag = level ? "-level" + std::to_string(level) : "";
    // With a launcher, let the queue consumer look up the previous best before
    // it submits this tape. Standalone games still project their own notices.
    const char* toast = std::getenv("TERRA_SCORE_TOAST");
    const bool launcher = toast && *toast;
    const auto suffix = on_exit ? "-exit" : launcher ? "-live" : "";
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    try {
        for (unsigned i = 0;; ++i) {
            auto folder = score_queue / ("score-" + std::to_string(best_score) + "-ship" + std::to_string(best_ship) + level_tag + version_tag + "-" + std::to_string(stamp) + "-" + std::to_string(i) + suffix);
            if (!fs::create_directory(folder)) continue;
            try {
                write(folder / "run.tdr", tape);
            } catch (...) {
                std::error_code ignored;
                fs::remove(folder, ignored);
                throw;
            }
            queued_score = best_score;
            if (launcher || on_exit) break;
            new_local_ship = best_ship;
            new_local_difficulty = level;
            new_local_rules = tape.rules & saturn_fix_rules;
            new_local_arcade = tape.arcade;
            new_local_enhanced = tape.enhanced;
            new_local_score = best_score;
            break;
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Cannot queue online highscore: %s\n", e.what());
    }
}

inline void observe_score(uint32_t field, uint16_t scene, uint32_t points, uint8_t ship, uint16_t pad,
                          uint32_t stage = 0, bool credit_ended = false, uint32_t difficulty_setting = UINT32_MAX) {
    const auto screen = scene >> 8;
    const bool start_screen = screen == 2 || (tape.arcade && (screen == 7 || screen == 12 || screen == 14 || screen == 15));
    if (start_screen && (last_score_scene >> 8) != screen) score_started = false;
    last_score_scene = scene;
    const bool selection = screen == (tape.arcade ? 10 : 11);
    const bool left_campaign = screen == 2 || screen == 5 || screen == (tape.arcade ? 7 : 9) ||
                               screen == 12 || screen == 14 || screen == 15 || (!tape.arcade && screen == 7);
    if (scoring_credit && (left_campaign || selection || (scene == 0x0602 && credit_ended))) {
        queue_score(field);
        scoring_credit = false;
    }
    if (left_campaign) {
        score_selected = false;
        score_started = start_screen && (score_started || (pad & (tape.arcade ? 0x0800 : 0x0c00)));
    } else if (selection) {
        score_selected = score_started;
    } else if (scene == 0x0602 && ship >= 1 && ship <= 4) {
        if (score_selected && stage == 0) {
            scoring_credit = !credit_ended;
            score_selected = score_started = score_played = false;
            best_score = queued_score = 0;
        }
        if (scoring_credit) {
            score_played |= (pad & (tape.arcade ? 0xf710 : 0xf708)) != 0;
            if (score_played && points > best_score) {
                best_score = points;
                best_ship = ship;
                best_difficulty = difficulty_setting < 8 ? uint8_t(difficulty_setting + 1) : 0;
            }
        }
    }
}

// Watching from the pause board abandons this credit rather than queuing it on shutdown.
inline bool abandon_score_on_exit = false;
inline void finish_recording() {
    if (score_queue.empty()) write(destination, tape);
    else if (!abandon_score_on_exit) queue_score(tape.fields, true);
}
}
