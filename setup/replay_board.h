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
    unsigned stage = 0; // Zero when unknown or not verified yet.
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
    struct Entry {
        uint32_t points;
        unsigned personal_ship; // Zero for another pilot or an unconfirmed ship.
    };
    std::vector<Entry> entries; // Edition order, including this pilot's other ships.
    bool from_cache = false;
    score_notice::Notice record(uint32_t points, unsigned ship);
};
RankEstimate load_rank_estimate(const std::filesystem::path& home, const std::string& edition,
                                const std::string& pilot, bool cached_only = false, int scoring_mask = 0);

ReplayBoard fetch_top_ten(std::filesystem::path home, std::string edition, std::string scoring_fixes = {});
ReplayBoard parse_replay_board(const std::string& body);
ReplayBoard fetch_replay_board(unsigned page, std::filesystem::path home, std::string edition, std::string settings, int difficulty = 0, std::string scoring_fixes = {}, int scoring_mask = -1);
}
