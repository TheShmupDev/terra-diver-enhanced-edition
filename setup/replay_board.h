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
    uint32_t personal_best() const;
    score_notice::Notice project(uint32_t points, unsigned ship) const;
private:
    unsigned personal_place() const;
};
RankEstimate load_rank_estimate(const std::string& edition, const std::string& pilot, unsigned difficulty, int scoring_mask);
score_notice::Notice live_rank_notice(uint32_t points, unsigned ship, std::string pilot, bool enhanced,
                                     bool arcade, unsigned difficulty, int scoring_mask);
score_notice::Notice queued_rank_notice(uint32_t points, unsigned ship, std::string pilot,
                                       std::filesystem::path replay, unsigned legacy_difficulty);


ReplayBoard fetch_top_ten(std::filesystem::path home, std::string edition, std::string scoring_fixes = {});
ReplayBoard parse_replay_board(const std::string& body);
ReplayBoard fetch_replay_board(unsigned page, std::filesystem::path home, std::string edition, std::string settings, int difficulty = 0, std::string scoring_fixes = {}, int scoring_mask = -1);
}
