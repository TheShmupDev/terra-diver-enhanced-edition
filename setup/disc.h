#pragma once
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <string>

namespace disc {
struct Progress {
    std::atomic<int> tracks{0};
    std::atomic<bool> cancel{false};
};
std::string sha1(const std::uint8_t *bytes, std::size_t length);
bool installed(const std::filesystem::path &library);
void import(const std::filesystem::path &selected, const std::filesystem::path &library, Progress &progress);
} // namespace disc
