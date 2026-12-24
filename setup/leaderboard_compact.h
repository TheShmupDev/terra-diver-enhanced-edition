#pragma once
#include "leaderboard_edition.h"
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace setup {
struct CompactScore {
    std::string pilot, value, place, replay;
    int ship, level, stage, scoring_mask;
    bool slowdown, pending;
    BoardEdition edition;
};
inline bool valid_compact_replay_id(std::string_view text) {
    return text.size() == 32 && text.find_first_not_of("0123456789abcdef") == text.npos;
}
inline bool read_compact_board(const std::string& body, std::vector<CompactScore>& out, int requested_edition) {
    std::istringstream lines(body);
    std::string line;
    if (!std::getline(lines, line) || (line != "TDC2" && line != "TDC3" && line != "TDC4" && line != "TDC5" && line != "TDC6" && line != "TDC7")) return false;
    const bool combined = line == "TDC7";
    if (requested_edition < 0 || size_t(requested_edition) >= std::size(board_edition_filters) ||
        (!combined && requested_edition == 0)) return false;
    const bool with_id = combined || line == "TDC6";
    const bool with_mode = with_id || line == "TDC5";
    const bool with_stage = with_mode || line == "TDC4";
    const bool with_status = with_stage || line == "TDC3";
    std::vector<CompactScore> rows;
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        std::string value, craft, slowdown, place, level, pilot, id, row_edition, pending = "0", stage = "0", scoring_mask = "-1";
        if (!std::getline(fields, value, '\t') || !std::getline(fields, craft, '\t') ||
            !std::getline(fields, slowdown, '\t') || !std::getline(fields, place, '\t') || !std::getline(fields, level, '\t') ||
            (with_status && !std::getline(fields, pending, '\t')) ||
            (with_stage && !std::getline(fields, stage, '\t')) ||
            (with_mode && (!std::getline(fields, scoring_mask, '\t') || (scoring_mask.size() != 1 || scoring_mask[0] < '0' || scoring_mask[0] > '7'))) ||
            (with_id && (!std::getline(fields, id, '\t') || (pending == "1" ? id != "-" : id != "-" && !valid_compact_replay_id(id)))) ||
            (combined && (!std::getline(fields, row_edition, '\t') ||
                          setup::combined_row_edition(row_edition) == setup::BoardEdition::Unknown ||
                          (requested_edition && row_edition != board_edition_filters[requested_edition]))) ||
            !std::getline(fields, pilot) ||
            (pending != "0" && pending != "1") || stage.size() != 1 || stage[0] < '0' || stage[0] > '6' ||
            level.size() != 1 || level[0] < '0' || level[0] > '8' ||
            value.empty() || value.size() > 10 || value.find_first_not_of("0123456789") != value.npos ||
            place.empty() || place.size() > 10 || place[0] == '0' || place.find_first_not_of("0123456789") != place.npos ||
            (slowdown != "0" && slowdown != "1") || craft.size() != 1 || craft[0] < '0' || craft[0] > '4' ||
            pilot.empty() || pilot.size() > 20 || pilot.find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") != pilot.npos || rows.size() == 10)
            return false;
        for (int i = int(value.size()) - 3; i > 0; i -= 3) value.insert(size_t(i), ",");
        rows.push_back({pilot, value, place, id == "-" ? "" : id, craft[0] - '0', level[0] - '0', stage[0] - '0', with_mode ? scoring_mask[0] - '0' : -1, slowdown == "1", pending == "1",
                        combined ? setup::combined_row_edition(row_edition) : setup::board_edition(board_edition_filters[requested_edition])});
    }
    out = std::move(rows);
    return true;
}

}
