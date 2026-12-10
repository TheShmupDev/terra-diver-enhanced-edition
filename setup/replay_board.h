#pragma once
#include "../src/desktop/score_notice.h"
#include "leaderboard_edition.h"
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
    BoardEdition edition = BoardEdition::Unknown;
    std::string title() const { return score.empty() ? pilot : pilot + " - " + score; }
};
inline const OnlineRun sample_run{"e3b7d71bafeb6f34aedfb9797fb44730", "Stage 1 sample", "", "ST-V Arcade · 90 seconds", {}, 0, false, 1, BoardEdition::Arcade};

struct ReplayBoard {
    std::vector<OnlineRun> runs;
    bool more = false;
    std::string notice;
    bool from_cache = false;
};
struct RankEstimate {
    struct Entry {
        uint32_t points;
        bool personal;
    };
    std::vector<Entry> entries; // Category order across all ships.
    score_notice::Notice project(uint32_t points, unsigned ship) const;
};
RankEstimate load_rank_estimate(const std::string& edition, const std::string& pilot, int scoring_mask = 0);
score_notice::Notice live_rank_notice(uint32_t points, unsigned ship, std::string pilot, bool enhanced,
                                     bool arcade, unsigned difficulty, int scoring_mask);
score_notice::Notice queued_rank_notice(uint32_t points, unsigned ship, std::string pilot,
                                       std::filesystem::path replay, unsigned legacy_difficulty);


ReplayBoard fetch_top_ten(std::filesystem::path home, std::string edition, std::string scoring_fixes = {});
ReplayBoard parse_replay_board(const std::string& body);
ReplayBoard fetch_replay_board(unsigned page, std::filesystem::path home, std::string edition, std::string settings, int difficulty = 0, std::string scoring_fixes = {}, int scoring_mask = -1);
}
