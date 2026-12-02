// Portable replay. Original editions use v1. Enhanced uses v2 with one extra rules byte. All integers are little endian; the file contains only
// power-on options and changes to the two digital pads, indexed by video field.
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
constexpr uint8_t enhanced_flag = 64;
constexpr auto max_bytes = 15 + 9ull * (max_fields + 1);
struct Tape {
    bool arcade = false, oubu = false, english = false, early = false;
    uint32_t fields = 0;
    std::vector<Change> changes;
    bool four_ships = false, no_slowdown = false, enhanced = false;
    uint8_t rules = 0;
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
inline void integer(std::vector<uint8_t>& bytes, uint32_t value, unsigned width) {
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
    auto number = [&](size_t at, unsigned width) {
        uint32_t value = 0;
        for (unsigned i = 0; i < width; ++i) value |= uint32_t(bytes[at + i]) << (8 * i);
        return value;
    };
    const size_t header = enhanced ? 11 : 10;
    if (bytes.size() < header + 4 || (bytes.size() - header - 4) % 9 || number(bytes.size() - 4, 4) != checksum(bytes, bytes.size() - 4))
        throw std::runtime_error("The replay is incomplete or damaged.");
    const auto flags = bytes[5];
    Tape result{bool(flags & 1), bool(flags & 2), bool(flags & 4), bool(flags & 8), number(6, 4), {}};
    result.four_ships = flags & 16;
    result.no_slowdown = flags & 32;
    result.enhanced = enhanced;
    result.rules = enhanced ? bytes[10] : 0;
    if ((flags & 128) || bool(flags & enhanced_flag) != enhanced ||
        (enhanced && (!result.arcade || result.oubu || result.rules > 31)) || !result.fields || result.fields > max_fields)
        throw std::runtime_error("Invalid replay options or duration.");
    for (size_t at = header; at < bytes.size() - 4; at += 9) {
        Change change{number(at, 4), {uint16_t(number(at + 4, 2)), uint16_t(number(at + 6, 2)), bool(bytes[at + 8])}};
        if (change.field > result.fields || (!result.changes.empty() && change.field <= result.changes.back().field) ||
            (change.pads.first & 7) || (change.pads.second & 7) || bytes[at + 8] > 1)
            throw std::runtime_error("Invalid controller data in the replay.");
        result.changes.push_back(change);
    }
    return result;
}

inline void write(const fs::path& path, const Tape& run) {
    std::vector<uint8_t> bytes{'T','D','R','P',uint8_t(run.enhanced ? 2 : 1),
        uint8_t(run.arcade | (run.oubu << 1) | (run.english << 2) | (run.early << 3) | (run.four_ships << 4) | (run.no_slowdown << 5) | (run.enhanced ? enhanced_flag : 0))};
    integer(bytes, run.fields, 4);
    if (run.enhanced) bytes.push_back(run.rules);
    for (const auto& change : run.changes) {
        integer(bytes, change.field, 4);
        integer(bytes, change.pads.first, 2);
        integer(bytes, change.pads.second, 2);
        bytes.push_back(change.pads.connected);
    }
    integer(bytes, checksum(bytes, bytes.size()), 4);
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
