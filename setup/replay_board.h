#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace setup {
struct OnlineRun {
    std::string id, pilot, score, details;
    std::string place;
    unsigned ship = 0;
    bool unverified = false;
    std::string title() const { return score.empty() ? pilot : pilot + " - " + score; }
};
inline const OnlineRun sample_run{"e3b7d71bafeb6f34aedfb9797fb44730", "Stage 1 sample", "", "ST-V Arcade · 90 seconds"};

struct ReplayBoard {
    std::vector<OnlineRun> runs;
    bool more = false;
    std::string notice;
};
ReplayBoard parse_replay_board(const std::string& body);
ReplayBoard fetch_replay_board(unsigned page, std::filesystem::path home, std::string edition, std::string settings, int difficulty = 0);
}
