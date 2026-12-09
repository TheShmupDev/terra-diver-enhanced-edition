#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>
#include <vector>

namespace setup::media {
namespace fs = std::filesystem;
using FileStamp = std::pair<uintmax_t, fs::file_time_type>;
using LibraryStamp = std::vector<FileStamp>;

inline std::optional<FileStamp> stamp(const fs::path& file) {
    if (file.empty()) return {};
    std::error_code error;
    if (!fs::is_regular_file(file, error) || error) return {};
    const auto size = fs::file_size(file, error);
    if (error) return {};
    const auto modified = fs::last_write_time(file, error);
    return error ? std::nullopt : std::optional<FileStamp>{{size, modified}};
}
}
