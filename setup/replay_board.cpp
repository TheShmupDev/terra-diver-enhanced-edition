#include "replay_board.h"
#include "replay_transport.h"
#include "preferences.h"
#include <algorithm>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace setup {
namespace fs = std::filesystem;
namespace {
const std::runtime_error invalid_board("Could not read the online leaderboard. Try refreshing it.");

// Older servers publish the same verified rows and replay IDs in the public score table.
ReplayBoard published_table(const std::string& body) {
    ReplayBoard board;
    if (body.find("<section id=\"rankings\">") == body.npos) throw invalid_board;
    auto pos = body.find("<table aria-label=\"Verified scores\">");
    if (pos == body.npos) {
        if (body.find("<h3>No verified scores yet</h3>") == body.npos) throw invalid_board;
        return board;
    }
    pos = body.find("<tbody>", pos);
    if (pos == body.npos) throw invalid_board;
    pos += 7;
    static const std::regex row(R"ROW(<tr><td>[0-9]+</td><td><a href="/r/([0-9a-f]{32})">([A-Za-z0-9 ._-]{1,20})</a><small>([^<>]{1,100})</small>(?:<small>[^<>]{1,180}</small>)?</td><td class="points">([0-9,]{1,15})</td><td><a href="/r/\1\.tdr" [^<>]{1,100}>[^<>]*</a></td></tr>)ROW");
    while (body.compare(pos, 8, "</tbody>") != 0) {
        const auto end = body.find("</tr>", pos);
        if (end == body.npos || end - pos > 700 || board.runs.size() == 100) throw invalid_board;
        std::smatch match;
        if (!std::regex_match(body.begin() + pos, body.begin() + end + 5, match, row)) throw invalid_board;
        board.runs.push_back({match[1], match[2], match[4], match[3]});
        pos = end + 5;
    }
    board.more = body.find(">Next</a>", pos) != body.npos;
    return board;
}
}

ReplayBoard parse_replay_board(const std::string& body) {
    if (body.compare(0, 5, "TDS3\t") != 0 && body.compare(0, 5, "TDS4\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && body.compare(0, 5, "TDS6\t") != 0 && body.compare(0, 5, "TDS7\t") != 0) return published_table(body);
    ReplayBoard board;
    std::istringstream lines(body);
    std::string line;
    std::getline(lines, line);
    if (line != "TDS3\t0" && line != "TDS3\t1" && line != "TDS4\t0" && line != "TDS4\t1" && line != "TDS5\t0" && line != "TDS5\t1" && line != "TDS6\t0" && line != "TDS6\t1" && line != "TDS7\t0" && line != "TDS7\t1") throw invalid_board;
    const bool with_stage = line.compare(0, 4, "TDS7") == 0;
    const bool with_status = with_stage || line.compare(0, 4, "TDS6") == 0;
    const bool icons = with_status || line.compare(0, 4, "TDS5") == 0;
    const bool ranked = icons || line.compare(0, 4, "TDS4") == 0;
    board.more = line.back() == '1';
    static const std::regex row(R"(([0-9a-f]{32})\t([A-Za-z0-9 ._-]{1,20})\t([0-9,]{1,15})\t([^\t\r\n<>]{1,256}))");
    while (std::getline(lines, line)) {
        unsigned ship = 0;
        std::string place;
        if (ranked) {
            const auto tab = line.find('\t');
            if (!tab || tab > 10 || line[0] == '0' || line.find_first_not_of("0123456789") != tab) throw invalid_board;
            place = line.substr(0, tab);
            line.erase(0, tab + 1);
        }
        if (icons) {
            if (line.size() < 2 || line[1] != '\t' || line[0] < '0' || line[0] > '4') throw invalid_board;
            ship = unsigned(line[0] - '0');
            line.erase(0, 2);
        }
        bool pending = false;
        if (with_status) {
            if (line.size() < 2 || line[1] != '\t' || (line[0] != '0' && line[0] != '1')) throw invalid_board;
            pending = line[0] == '1';
            line.erase(0, 2);
        }
        unsigned stage = 0;
        if (with_stage) {
            if (line.size() < 2 || line[1] != '\t' || line[0] < '0' || line[0] > '6') throw invalid_board;
            stage = unsigned(line[0] - '0');
            line.erase(0, 2);
        }
        std::smatch match;
        if (board.runs.size() == 100 || !std::regex_match(line, match, row)) throw invalid_board;
        board.runs.push_back({match[1], match[2], match[3], match[4], place, ship, pending, stage});
    }
    return board;
}
static ReplayBoard read_score_file(const fs::path& cache, int difficulty) {
    constexpr size_t limit = 128 * 1024;
    std::ifstream file(cache, std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (size <= 0 || size > limit) throw invalid_board;
    std::string body(static_cast<size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(body.data(), size)) throw invalid_board;
    if (body.compare(0, 5, "TDS7\t") != 0 && body.compare(0, 5, "TDS6\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && (difficulty || body.compare(0, 5, "TDS4\t") != 0)) throw std::runtime_error("Single-credit scores are unavailable.");
    auto board = parse_replay_board(body);
    board.from_cache = true;
    return board;
}

static fs::path stage_cache_path(fs::path cache) {
    cache += ".stages";
    return cache;
}
static ReplayBoard read_cached_board(const fs::path& cache, int difficulty) {
    try { return read_score_file(stage_cache_path(cache), difficulty); }
    catch (const std::exception&) { return read_score_file(cache, difficulty); }
}

static std::string board_cache_key(const std::string& edition, const std::string& settings,
                                    const std::string& fixes, int mask) {
    if (edition != "arcade" && edition != "saturn") return settings;
    if (fixes != "on" && fixes != "off" && fixes != "all" && !fixes.empty())
        throw std::invalid_argument("Invalid scoring fixes filter.");
    if (edition == "arcade" && mask > 0) return settings + "/scoring-mask-" + std::to_string(mask);
    if (fixes.empty() || fixes == "off") return settings; // Keep existing stock Saturn caches.
    return settings + "/scoring-fixes-" + fixes;
}

static ReplayBoard fetch_board_page(unsigned page, const fs::path& home, const std::string& edition,
                                   const std::string& cache_key, const std::string& settings_query, int difficulty) {
    constexpr size_t limit = 128 * 1024;
    const auto level = difficulty ? std::to_string(difficulty) : "all";
    auto cache = home / "single-credit-boards" / edition / cache_key / level / (std::to_string(page) + ".scores");
    const auto url = std::string(replay_server) + "/leaderboard?format=single-credit&levels=1&pending=1&stages=1&edition=" + edition + settings_query + "&difficulty=" + level + "&page=" + std::to_string(page);
    try {
        auto body = transfer({url}, limit);
        if (body.compare(0, 5, "TDS7\t") != 0 && body.compare(0, 5, "TDS6\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && (difficulty || body.compare(0, 5, "TDS4\t") != 0)) throw std::runtime_error("Single-credit scores are unavailable.");
        auto board = parse_replay_board(body);
        try {
            fs::create_directories(cache.parent_path());
            write_settings_file(stage_cache_path(cache), body);
        } catch (const std::exception&) {
            board.notice = "Scores loaded. Could not save this page for offline viewing.";
        }
        return board;
    } catch (const std::exception& error) {
        auto board = read_cached_board(cache, difficulty);
        board.notice = std::string(error.what()) + " Showing saved scores.";
        return board;
    }
}

ReplayBoard fetch_replay_board(unsigned page, fs::path home, std::string edition, std::string settings, int difficulty, std::string scoring_fixes, int scoring_mask) {
    const auto cache = board_cache_key(edition, settings, scoring_fixes, scoring_mask);
    const bool combined = edition == "arcade" || edition == "saturn";
    const auto fixes_query = combined && !scoring_fixes.empty() ? "&scoring_fixes=" + scoring_fixes : "";
    const auto mask_query = edition == "arcade" && scoring_mask >= 0 ? "&scoring_mask=" + std::to_string(scoring_mask) : "";
    return fetch_board_page(page, home, edition, cache, "&settings=" + settings + fixes_query + mask_query, difficulty);
}

ReplayBoard fetch_top_ten(fs::path home, std::string edition, std::string scoring_fixes) {
    // Match the website's default Enhanced board, including all three scoring fixes.
    auto board = edition == "enhanced"
        ? fetch_board_page(1, home, edition, "scoring-fixes", "&settings=bonus-step&settings=bonus-cap&settings=bomb-stock", 0)
        : fetch_replay_board(1, home, edition, "all", 0, std::move(scoring_fixes));
    if (board.runs.size() > 10) board.runs.resize(10);
    return board;
}

RankEstimate load_rank_estimate(const fs::path& home, const std::string& edition,
                                const std::string& pilot, bool cached_only, int scoring_mask) {
    if (scoring_mask < 0 || scoring_mask > 7) throw std::invalid_argument("Invalid live scoring mask.");
    const std::string fixes = scoring_mask ? "on" : "off";
    const int exact_mask = edition == "arcade" ? scoring_mask : -1;
    const auto cache = board_cache_key(edition, "all", fixes, exact_mask);
    RankEstimate result;
    auto same_pilot = [](const std::string& a, const std::string& b) {
        auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : int(c); };
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
                                                 [&](char x, char y) { return lower(x) == lower(y); });
    };
    unsigned expected_place = 1;
    for (unsigned page = 1;; ++page) {
        const auto board = cached_only
            ? read_cached_board(home / "single-credit-boards" / edition / cache / "all" / (std::to_string(page) + ".scores"), 0)
            : fetch_replay_board(page, home, edition, "all", 0, fixes, exact_mask);
        result.from_cache |= board.from_cache;
        for (const auto& run : board.runs) {
            if (run.place != std::to_string(expected_place)) throw invalid_board;
            auto value = run.score;
            value.erase(std::remove(value.begin(), value.end(), ','), value.end());
            const auto points = std::stoull(value);
            if (points > UINT32_MAX) throw invalid_board;
            const bool personal = same_pilot(pilot, run.pilot);
            // Older cached feeds omit the ship. A personal record there cannot support a ship-specific estimate.
            if (personal && !run.ship && !run.unverified) throw invalid_board;
            result.entries.push_back({uint32_t(points), personal ? run.ship : 0});
            ++expected_place;
        }
        if (!board.more) return result;
        if (board.runs.size() != 100) throw invalid_board;
    }
}

score_notice::Notice RankEstimate::record(uint32_t points, unsigned ship) {
    if (!ship || ship > 4)
        return score_notice::result(points);
    const auto best = std::find_if(entries.begin(), entries.end(), [ship](const Entry& e) { return e.personal_ship == ship; });
    const unsigned previous = best == entries.end() ? 0 : unsigned(best - entries.begin()) + 1;
    auto place = previous;
    if (!previous || points > best->points) {
        if (previous) entries.erase(best);
        // Earlier submissions win ties. Other ships flown by this pilot keep their places in the comparison.
        const auto next = std::find_if(entries.begin(), entries.end(), [points](const Entry& e) { return e.points < points; });
        place = unsigned(next - entries.begin()) + 1;
        entries.insert(next, {points, ship});
    }
    return score_notice::result(points, place, previous);
}
}
