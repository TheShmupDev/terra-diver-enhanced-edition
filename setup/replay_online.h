#pragma once
#include "replay_board.h"
#include "../src/desktop/score_notice.h"
#include <filesystem>
#include <string>

namespace setup {
inline constexpr char replay_watch_prefix[] = "terradiver://watch/";
std::string watch_replay_id(const std::string& uri);

struct ReplayTransfer {
    std::string link, error;
    std::filesystem::path download, saved;
    bool retry = false;
};
struct PilotLink {
    std::string code, id, name;
    bool expired = false;
};
PilotLink begin_pilot_link(std::filesystem::path home);
PilotLink check_pilot_link(std::filesystem::path home, std::string code);
score_notice::Notice fetch_score_placement(const std::string& id);
ReplayTransfer share_online(std::filesystem::path path, std::string pilot, std::filesystem::path settings_file);
ReplayTransfer submit_pending_score(std::filesystem::path path, std::filesystem::path settings_file);
std::filesystem::path online_replay_path(const OnlineRun& run, const std::filesystem::path& home);
ReplayTransfer save_online_run(OnlineRun run, std::filesystem::path home);
ReplayTransfer fetch_online(std::string link, std::filesystem::path home);
}
