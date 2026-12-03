#pragma once
#include "../src/desktop/score_notice.h"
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
    bool from_cache = false;
};
struct RankEstimate {
    std::vector<uint32_t> rivals;
    uint32_t personal_best = 0;
    unsigned place = 0;
    bool from_cache = false;
    score_notice::Notice record(uint32_t points);
};
RankEstimate load_rank_estimate(const std::filesystem::path& home, const std::string& edition,
                                const std::string& pilot, bool cached_only = false);

ReplayBoard fetch_top_ten(std::filesystem::path home, std::string edition);
ReplayBoard parse_replay_board(const std::string& body);
ReplayBoard fetch_replay_board(unsigned page, std::filesystem::path home, std::string edition, std::string settings, int difficulty = 0);
}
