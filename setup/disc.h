#pragma once
#include "media_stamp.h"
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <string>

namespace disc {
struct Progress {
    std::atomic<int> tracks{0};
    std::atomic<bool> cancel{false};
    std::atomic<uint64_t> bytes{0}, total_bytes{0};
    void begin_bytes(uint64_t total) {
        total_bytes = 0;
        bytes = 0;
        total_bytes = total;
    }
};
std::string sha1(const std::uint8_t *bytes, std::size_t length);
std::string file_sha1(const std::filesystem::path &path, Progress &progress);
bool installed(const std::filesystem::path &library);
std::optional<setup::media::LibraryStamp> installed_stamp(const std::filesystem::path& library);
bool verified(const std::filesystem::path& library, Progress& progress);
void import(const std::filesystem::path &selected, const std::filesystem::path &library, Progress &progress);
} // namespace disc
