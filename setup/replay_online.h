#pragma once
#include "replay_board.h"
#include <filesystem>
#include <string>

namespace setup {
inline constexpr char replay_server[] = "https://shmupdev.com";
struct ReplayTransfer {
    std::string link, error;
    std::filesystem::path download, saved;
};
ReplayTransfer share_online(std::filesystem::path path, std::string pilot, std::filesystem::path settings_file);
std::filesystem::path online_replay_path(const OnlineRun& run, const std::filesystem::path& home);
ReplayTransfer save_online_run(OnlineRun run, std::filesystem::path home);
ReplayTransfer fetch_online(std::string link, std::filesystem::path home);
}
