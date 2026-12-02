// Portable replays store power-on options and digital pad changes by video field.
// Integers are little endian. Enhanced (v2) adds one rules byte to the v1 header.
#pragma once
#include <cstdint>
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
enum ReplayFlag : uint8_t {
    Arcade = 1, LegacyOubu = 2, English = 4, EarlySprites = 8,
    FourShips = 16, NoSlowdown = 32, Enhanced = 64, AssistedInput = 128
};
constexpr auto max_bytes = 15 + 9ull * (max_fields + 1);
struct Tape {
    bool arcade = false, oubu = false, english = false, early = false;
    uint32_t fields = 0;
    std::vector<Change> changes;
    bool four_ships = false, no_slowdown = false, enhanced = false;
    uint8_t rules = 0;
    bool assisted_input = false;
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
        throw std::runtime_error("Choose a Terra Diver replay (.tdr).");
    const bool enhanced = bytes[4] == 2;
    if (!enhanced && bytes[4] != 1) throw std::runtime_error("Unsupported Terra Diver replay version.");
    auto read_little_endian = [&](size_t offset, unsigned width) {
        uint32_t value = 0;
        for (unsigned i = 0; i < width; ++i) value |= uint32_t(bytes[offset + i]) << (8 * i);
        return value;
    };
    const size_t header_size = enhanced ? 11 : 10;
    const size_t checksum_offset = bytes.size() - 4;
    constexpr size_t change_size = 9;
    if (checksum_offset < header_size || (checksum_offset - header_size) % change_size != 0 ||
        read_little_endian(checksum_offset, 4) != checksum(bytes, checksum_offset))
        throw std::runtime_error("The replay is incomplete or damaged.");

    const auto flags = bytes[5];
    Tape result;
    result.arcade = flags & Arcade;
    result.oubu = flags & LegacyOubu;
    result.english = flags & English;
    result.early = flags & EarlySprites;
    result.four_ships = flags & FourShips;
    result.no_slowdown = flags & NoSlowdown;
    result.enhanced = enhanced;
    result.assisted_input = flags & AssistedInput;
    result.rules = enhanced ? bytes[10] : 0;
    result.fields = read_little_endian(6, 4);
    if (bool(flags & Enhanced) != enhanced ||
        (enhanced && (!result.arcade || result.oubu || result.rules > 31)) || !result.fields || result.fields > max_fields)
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
    std::vector<uint8_t> bytes{'T', 'D', 'R', 'P', uint8_t(run.enhanced ? 2 : 1), flags};
    append_little_endian(bytes, run.fields, 4);
    if (run.enhanced) bytes.push_back(run.rules);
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
