#pragma once
#include <filesystem>
#include <string>

namespace setup {
inline constexpr char replay_server[] = "https://shmupdev.com";
struct ReplayTransfer {
    std::string link, error;
    std::filesystem::path download;
};
ReplayTransfer share_online(std::filesystem::path path, std::string pilot, std::filesystem::path settings_file);
ReplayTransfer fetch_online(std::string link, std::filesystem::path home);
}
