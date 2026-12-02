#include "replay_board.h"
#include <regex>
#include <sstream>
#include <stdexcept>

namespace setup {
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
    if (body.compare(0, 5, "TDS3\t") != 0 && body.compare(0, 5, "TDS4\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && body.compare(0, 5, "TDS6\t") != 0) return published_table(body);
    ReplayBoard board;
    std::istringstream lines(body);
    std::string line;
    std::getline(lines, line);
    if (line != "TDS3\t0" && line != "TDS3\t1" && line != "TDS4\t0" && line != "TDS4\t1" && line != "TDS5\t0" && line != "TDS5\t1" && line != "TDS6\t0" && line != "TDS6\t1") throw invalid_board;
    const bool with_status = line.compare(0, 4, "TDS6") == 0;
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
        std::smatch match;
        if (board.runs.size() == 100 || !std::regex_match(line, match, row)) throw invalid_board;
        board.runs.push_back({match[1], match[2], match[3], match[4], place, ship, pending});
    }
    return board;
}
}
