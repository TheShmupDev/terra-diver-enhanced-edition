#pragma once
#include "saturn/sh2.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>
namespace terra_stv_media {
inline std::filesystem::path imported_bullet_track(const std::filesystem::path& cart_directory) {
    const auto root = cart_directory.parent_path();
    const auto portable = root / "disc" / "track01.bin";
    if (std::filesystem::is_regular_file(portable)) return portable;
    // The source importer retains the split-track CUE at its original path.
    std::ifstream location(root.parent_path() / "disc-location.txt");
    std::string line;
    if (!std::getline(location, line)) return {};
    const auto cue = std::filesystem::u8path(line);
    std::ifstream tracks(cue);
    while (std::getline(tracks, line)) {
        std::istringstream record(line);
        std::string field, file;
        // CUE paths contain literal backslashes on Windows, including inside quotes.
        if (record >> field && field == "FILE" && record >> std::quoted(file, '"', '\0'))
            return cue.parent_path() / std::filesystem::u8path(file);
    }
    return {};
}

inline bool read_rev_a_bullets(const std::filesystem::path& path, std::vector<uint8_t>& pack) {
    std::ifstream track(path, std::ios::binary);
    pack.resize(523528);
    for (size_t at = 0; track && at < pack.size(); at += 2048) {
        track.seekg((3624 + at / 2048) * 2352 + 16);
        track.read(reinterpret_cast<char*>(pack.data() + at), std::min<size_t>(2048, pack.size() - at));
    }
    return track && sh2_crc32(pack.data(), pack.size()) == 0xee8c6c8b;
}

inline auto imported_track(const std::filesystem::path& cartridge) {
    return imported_bullet_track(cartridge.parent_path());
}
}
