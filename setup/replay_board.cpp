#include "../src/replay.h"
#include "replay_board.h"
#include "replay_transport.h"
#include "preferences.h"
#include <algorithm>
#include <chrono>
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

static ReplayBoard parse_combined_board(const std::string& body) {
    ReplayBoard board;
    std::istringstream lines(body);
    std::string line;
    if (!std::getline(lines, line) || (line != "TDS8\t0" && line != "TDS8\t1")) throw invalid_board;
    board.more = line.back() == '1';
    static const std::regex row(R"(([1-9][0-9]{0,9})\t([0-4])\t([01])\t([0-6])\t([0-9a-f]{32}|-)\t([A-Za-z0-9 ._-]{1,20})\t([0-9,]{1,15})\t(arcade|saturn)\t([^\t\r\n<>]{1,256}))");
    while (std::getline(lines, line)) {
        std::smatch m;
        if (board.runs.size() == 100 || !std::regex_match(line,m,row)) throw invalid_board;
        const bool pending = m[3] == "1";
        if (pending && m[5] != "-") throw invalid_board;
        board.runs.push_back({m[5] == "-" ? "" : m[5].str(), m[6], m[7], m[9], m[1],
            unsigned(m[2].str()[0]-'0'), pending, unsigned(m[4].str()[0]-'0'),
            combined_row_edition(m[8].str())});
    }
    return board;
}

ReplayBoard parse_replay_board(const std::string& body) {
    if (body.compare(0, 5, "TDS8\t") == 0) return parse_combined_board(body);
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
static ReplayBoard parse_scoped_board(const std::string& body, int difficulty, std::string_view edition) {
    if (body.compare(0, 5, "TDS8\t") == 0) {
        auto board = parse_combined_board(body);
        for (const auto& run : board.runs)
            if (edition != "all" && run.edition != board_edition(edition)) throw invalid_board;
        return board;
    }
    if (edition == "all") throw std::runtime_error("All editions is unavailable. Choose Arcade or Saturn.");
    if (body.compare(0, 5, "TDS7\t") != 0 && body.compare(0, 5, "TDS6\t") != 0 &&
        body.compare(0, 5, "TDS5\t") != 0 && (difficulty || body.compare(0, 5, "TDS4\t") != 0))
        throw std::runtime_error("Single-credit scores are unavailable.");
    auto board = parse_replay_board(body);
    for (auto& run : board.runs) run.edition = setup::board_edition(edition);
    return board;
}

static ReplayBoard read_score_file(const fs::path& cache, int difficulty, std::string_view edition) {
    constexpr size_t limit = 128 * 1024;
    std::ifstream file(cache, std::ios::binary | std::ios::ate);
    auto size = file.tellg();
    if (size <= 0 || size > limit) throw invalid_board;
    std::string body(static_cast<size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(body.data(), size)) throw invalid_board;
    auto board = parse_scoped_board(body, difficulty, edition);
    board.from_cache = true;
    return board;
}

static fs::path stage_cache_path(fs::path cache) {
    cache += ".stages";
    return cache;
}
static ReplayBoard read_cached_board(const fs::path& cache, int difficulty, std::string_view edition) {
    try { return read_score_file(stage_cache_path(cache), difficulty, edition); }
    catch (const std::exception&) { return read_score_file(cache, difficulty, edition); }
}

static std::string board_cache_key(const std::string& edition, const std::string& settings,
                                    const std::string& fixes, int mask) {
    if (edition != "arcade" && edition != "saturn" && edition != "all") return settings;
    if (fixes != "on" && fixes != "off" && fixes != "all" && !fixes.empty())
        throw std::invalid_argument("Invalid scoring fixes filter.");
    if (edition == "arcade" && mask > 0) return settings + "/scoring-mask-" + std::to_string(mask);
    if (fixes.empty() || fixes == "off") return settings; // Keep existing stock Saturn caches.
    return settings + "/scoring-fixes-" + fixes;
}

static ReplayBoard fetch_board_page(unsigned page, const fs::path& home, const std::string& edition,
                                   const std::string& cache_key, const std::string& settings_query, int difficulty) {
    constexpr size_t limit = 128 * 1024;
    const auto level = (edition == "all" ? difficulty >= 0 : difficulty > 0) ? std::to_string(difficulty) : "all";
    auto cache = home / "single-credit-boards" / edition / cache_key / level / (std::to_string(page) + ".scores");
    // The legacy feed picks each pilot's best before filtering by difficulty.
    const bool scoped = edition == "all" || (difficulty > 0 && (edition == "arcade" || edition == "saturn"));
    const auto url = std::string(replay_server) + "/leaderboard?format=single-credit&levels=1&pending=1&stages=1&edition=" + edition + (scoped ? "&board=combined" : "") + settings_query + "&difficulty=" + level + "&page=" + std::to_string(page);
    try {
        auto body = transfer({url}, limit);
        auto board = parse_scoped_board(body, difficulty, edition);
        try {
            fs::create_directories(cache.parent_path());
            write_settings_file(stage_cache_path(cache), body);
        } catch (const std::exception&) {
            board.notice = "Scores loaded. Could not save this page for offline viewing.";
        }
        return board;
    } catch (const std::exception& error) {
        try {
            auto board = read_cached_board(cache, difficulty, edition);
            board.notice = std::string(error.what()) + " Showing saved scores.";
            return board;
        } catch (const std::exception&) {
            if (edition == "all") throw std::runtime_error("All editions is unavailable. Choose Arcade or Saturn.");
            throw;
        }
    }
}

ReplayBoard fetch_replay_board(unsigned page, fs::path home, std::string edition, std::string settings, int difficulty, std::string scoring_fixes, int scoring_mask) {
    const auto cache = board_cache_key(edition, settings, scoring_fixes, scoring_mask);
    const bool combined = edition == "arcade" || edition == "saturn" || edition == "all";
    const auto fixes_query = combined && !scoring_fixes.empty() ? "&scoring_fixes=" + scoring_fixes : "";
    const auto mask_query = edition == "arcade" && scoring_mask >= 0 ? "&scoring_mask=" + std::to_string(scoring_mask) : "";
    return fetch_board_page(page, home, edition, cache, "&settings=" + settings + fixes_query + mask_query, difficulty);
}

ReplayBoard fetch_top_ten(fs::path home, std::string edition, std::string scoring_fixes) {
    // Match the website's default Enhanced board, including all three scoring fixes.
    auto board = edition == "enhanced"
        ? fetch_board_page(1, home, edition, "scoring-fixes", "&settings=bonus-step&settings=bonus-cap&settings=bomb-stock", 0)
        : fetch_replay_board(1, home, edition, "all", edition == "all" ? 4 : 0, std::move(scoring_fixes));
    if (board.runs.size() > 10) board.runs.resize(10);
    return board;
}

RankEstimate load_rank_estimate(const std::string& edition, const std::string& pilot, unsigned difficulty, int scoring_mask) {
    if ((edition != "arcade" && edition != "saturn") || pilot.empty() || difficulty < 1 || difficulty > 8 ||
        scoring_mask < 0 || scoring_mask > 7)
        throw std::invalid_argument("Invalid live rank request.");
    // The combined API filters before ranking. With an explicit edition it takes
    // the raw game level. Only the all-editions viewer uses comparison buckets.
    const std::string url = std::string(replay_server) + "/leaderboard?format=single-credit&levels=1&edition=" + edition +
        "&board=combined&settings=all&scoring_fixes=" + (scoring_mask ? "on" : "off") +
        "&difficulty=" + std::to_string(difficulty) + "&verification=verified&page=";
    RankEstimate result;
    auto same_pilot = [](const std::string& a, const std::string& b) {
        auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : int(c); };
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
                                                 [&](char x, char y) { return lower(x) == lower(y); });
    };
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(4);
    bool found_pilot = false;
    for (unsigned page = 1;; ++page) {
        const auto seconds = std::chrono::duration<double>(deadline - Clock::now()).count();
        if (seconds < 0.010) throw invalid_board;
        const auto body = transfer({"--connect-timeout", "2", "--max-time", std::to_string(seconds),
                                    "--header", "Cache-Control: no-cache", url + std::to_string(page)}, 128 * 1024);
        const auto board = parse_combined_board(body);
        for (const auto& run : board.runs) {
            if (run.unverified || run.edition != board_edition(edition) ||
                run.place != std::to_string(result.entries.size() + 1)) throw invalid_board;
            auto value = run.score;
            value.erase(std::remove(value.begin(), value.end(), ','), value.end());
            const auto points = std::stoull(value);
            if (points > UINT32_MAX || (!result.entries.empty() && points > result.entries.back().points)) throw invalid_board;
            const bool personal = same_pilot(pilot, run.pilot);
            if (personal && found_pilot) throw invalid_board;
            found_pilot |= personal;
            result.entries.push_back({uint32_t(points), personal});
        }
        if (!board.more) return result;
        if (board.runs.size() != 100) throw invalid_board;
    }
}

unsigned RankEstimate::personal_place() const {
    const auto best = std::find_if(entries.begin(), entries.end(), [](const Entry& e) { return e.personal; });
    return best == entries.end() ? 0 : unsigned(best - entries.begin()) + 1;
}

uint32_t RankEstimate::personal_best() const {
    const auto place = personal_place();
    return place ? entries[place - 1].points : 0;
}

score_notice::Notice RankEstimate::project(uint32_t points, unsigned ship) const {
    if (!ship || ship > 4) return score_notice::result(points);
    const unsigned previous = personal_place();
    // A lower or tied score does not place: the pilot's best remains ranked.
    if (previous && points <= entries[previous - 1].points) return score_notice::not_personal_best(points, previous);
    // Earlier verified submissions win ties. Remove the old personal entry from
    // the calculation, but don't mutate the verified snapshot with this result.
    unsigned place = 1;
    for (const auto& entry : entries) {
        if (entry.points < points) break;
        if (!entry.personal) ++place;
    }
    return score_notice::result(points, place, previous);
}

score_notice::Notice live_rank_notice(uint32_t points, unsigned ship, std::string pilot, bool enhanced,
                                     bool arcade, unsigned difficulty, int scoring_mask) {
    auto notice = score_notice::result(points);
    try {
        if (ship && ship <= 4 && !pilot.empty())
            notice = load_rank_estimate(arcade ? "arcade" : "saturn", pilot, difficulty, scoring_mask).project(points, ship);
    } catch (const std::exception&) {
        // A transport failure or partial board is not an empty leaderboard.
    }
    return score_notice::with_run_details(std::move(notice), enhanced, arcade, difficulty, scoring_mask);
}

score_notice::Notice queued_rank_notice(uint32_t points, unsigned ship, std::string pilot,
                                       fs::path replay, unsigned legacy_difficulty) {
    try {
        const auto run = terra_replay::read(replay);
        const int mask = run.rules & terra_replay::saturn_fix_rules;
        // A native options change can make the played credit differ from the boot header.
        const auto played = terra_replay::reported_difficulty(replay);
        return live_rank_notice(points, ship, std::move(pilot), run.enhanced, run.arcade,
                                played ? played : run.difficulty ? run.difficulty : legacy_difficulty, mask);
    } catch (const std::exception&) {
        // Unsupported, missing or corrupt provenance cannot name a board.
        return score_notice::result(points);
    }
}
}
