#include "replay_online.h"
#include "system_curl.h"
#include "preferences.h"
#include "../src/replay.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <memory>
#include <sstream>

namespace setup {
namespace {
namespace fs = std::filesystem;
const std::string prefix = std::string(replay_server) + "/r/";
bool valid_id(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}
struct RetryTransfer : std::runtime_error { using std::runtime_error::runtime_error; };
std::string transfer(std::vector<std::string> options, size_t limit) {
    std::vector<std::string> arguments{system_curl(), "--disable", "--silent", "--proto", "=https",
        "--connect-timeout", "8", "--max-time", "90", "--max-filesize", std::to_string(limit),
        "--write-out", "%{http_code}"};
    arguments.insert(arguments.end(), options.begin(), options.end());
    std::vector<const char*> argv;
    for (const auto& arg : arguments) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(start_curl(argv.data(), true), SDL_DestroyProcess);
    if (!process) throw RetryTransfer("Cannot start curl. Install curl to use replay links.");
    int status = -1;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> output(SDL_ReadProcess(process.get(), &size, &status), SDL_free);
    if (curl_exit_code(process.get(), status) || !output || size < 3 || size > limit + 3)
        throw RetryTransfer("Could not reach the replay server. Please try again.");
    std::string result(static_cast<const char*>(output.get()), size);
    auto http = result.substr(size - 3);
    result.resize(size - 3);
    if (http == "429") throw RetryTransfer("Too many requests. Try again in a minute.");
    if (http == "408" || http[0] == '5') throw RetryTransfer("Replay service temporarily unavailable.");
    if (http == "404") throw std::runtime_error("This replay link could not be found.");
    if (http != "200") {
        if ((http == "400" || http == "409" || http == "422") && result.size() <= 200) throw std::runtime_error(result);
        throw std::runtime_error("Replay server returned HTTP " + http + ".");
    }
    return result;
}
}
static ReplayTransfer upload(fs::path path, std::string pilot, fs::path settings_file, bool automatic) {
    try {
        if (terra_replay::read(path).assisted_input)
            throw std::runtime_error("Automated recordings are for local playback only.");
        const Preferences settings(settings_file);
        if (automatic) pilot = settings.get("online", "board_name", "");
        if (!pilot.empty() && !valid_board_name(pilot))
            throw std::runtime_error("Use letters, numbers, spaces, dots, underscores or hyphens for your pilot name.");
        if (!settings.online_enabled("replay_uploads"))
            throw std::runtime_error("Replay uploads are off in Experimental.");
        if (!pilot.empty() && !settings.online_enabled("score_uploads"))
            throw std::runtime_error("Score uploads are off in Experimental.");
        if (automatic && (pilot.empty() || settings.score_queue().empty() ||
            path.parent_path().parent_path() != settings.score_queue()))
            throw std::runtime_error("Online highscore settings changed.");
        std::vector<std::string> args{"--header", "Content-Type: application/octet-stream", "--header", "X-Terra-Pilot: " + pilot};
        const auto points = automatic ? terra_replay::reported_score(path) : 0;
        if (points) args.insert(args.end(), {"--header", "X-Terra-Reported-Score: " + std::to_string(points)});
        args.insert(args.end(), {"--data-binary", "@" + path.u8string(), std::string(replay_server) + "/api/replays"});
        const auto id = transfer(std::move(args), 2048);
        if (!valid_id(id)) throw RetryTransfer("The server returned an invalid replay link.");
        if (!pilot.empty()) {
            const auto folder = settings_file.parent_path() / "score-receipts";
            try {
                fs::create_directories(folder);
                write_settings_file(folder / (id + ".pending"), "");
            } catch (const std::exception&) {
                throw RetryTransfer("Cannot save the pending leaderboard result.");
            }
        }
        return {prefix + id, {}, {}};
    } catch (const RetryTransfer& e) { return {{}, e.what(), {}, {}, true}; }
    catch (const std::exception& e) { return {{}, e.what(), {}}; }
}
ReplayTransfer share_online(fs::path path, std::string pilot, fs::path settings_file) {
    return upload(path, pilot, settings_file, false);
}

ReplayTransfer submit_pending_score(fs::path path, fs::path settings_file) {
    auto result = upload(path, {}, settings_file, true);
    if (!result.retry) {
        std::error_code ignored;
        fs::remove(path, ignored);
        fs::remove(path.parent_path(), ignored);
    }
    return result;
}

score_notice::Notice fetch_score_placement(const std::string& id) {
    using score_notice::Icon;
    if (!valid_id(id)) throw std::runtime_error("Invalid highscore receipt.");
    const auto body = transfer({std::string(replay_server) + "/api/replays/" + id + "/placement"}, 128);
    if (body == "pending") return {};
    if (body == "unranked") return {Icon::Unranked, "Replay verified. This run did not earn a leaderboard place."};
    if (body == "failed") return {Icon::Error, "Replay verification failed. This run did not earn a leaderboard place."};
    std::istringstream fields(body);
    std::string status, extra;
    int place, previous;
    if (!(fields >> status >> place >> previous) || fields >> extra ||
        status != "ranked" || place < 1 || previous < -1)
        throw std::runtime_error("Invalid leaderboard placement.");
    auto message = "Verified at #" + std::to_string(place);
    if (previous == -1) return {Icon::Place, message};
    if (!previous) return {Icon::Place, message + " · First entry on the board"};
    if (place < previous) {
        const int gain = previous - place;
        return {Icon::Gain, message + " · Up " + std::to_string(gain) + (gain == 1 ? " place" : " places") +
               " from #" + std::to_string(previous)};
    }
    return {Icon::Place, message + " · Best #" + std::to_string(previous) + " · 0 places gained"};
}

ReplayTransfer fetch_online(std::string link, fs::path home) {
    fs::path folder;
    try {
        size_t start = prefix.size();
        if (link.compare(0, start, prefix) != 0) {
            // Older launchers shared numeric HTTPS links. Import only the ID and
            // always fetch it from the public replay service.
            const auto path = link.find("/r/", 8);
            if (link.compare(0, 8, "https://") != 0 || path == std::string::npos || path == 8 ||
                link.find_first_not_of("0123456789.", 8) != path)
                throw std::runtime_error("Copy a ShmupDev replay link, then choose Import copied link.");
            start = path + 3;
        }
        auto id = link.substr(start);
        if (id.size() == 36 && id.substr(32) == ".tdr") id.resize(32);
        if (!valid_id(id)) throw std::runtime_error("The copied replay link is incomplete.");
        auto data = transfer({prefix + id + ".tdr"}, terra_replay::max_bytes);
        for (;;) {
            auto candidate = home / ("replay-import-" + std::to_string(SDL_GetPerformanceCounter()));
            if (fs::create_directory(candidate)) { folder = candidate; break; }
        }
        auto path = folder / (id + ".tdr");
        std::ofstream file(path, std::ios::binary);
        file.write(data.data(), data.size());
        file.close();
        if (!file) throw std::runtime_error("Could not save the downloaded replay.");
        terra_replay::read(path);
        return {{}, {}, path};
    } catch (const std::exception& e) {
        std::error_code ignored;
        if (!folder.empty()) fs::remove_all(folder, ignored);
        return {{}, e.what(), {}};
    }
}

ReplayBoard fetch_replay_board(unsigned page, fs::path home, std::string edition, std::string settings, int difficulty) {
    constexpr size_t limit = 128 * 1024;
    const auto level = difficulty ? std::to_string(difficulty) : "all";
    auto cache = home / "single-credit-boards" / edition / settings / level / (std::to_string(page) + ".scores");
    const auto url = std::string(replay_server) + "/leaderboard?format=single-credit&levels=1&pending=1&edition=" + edition + "&settings=" + settings + "&difficulty=" + level + "&page=" + std::to_string(page);
    try {
        auto body = transfer({url}, limit);
        if (body.compare(0, 5, "TDS6\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && (difficulty || body.compare(0, 5, "TDS4\t") != 0)) throw std::runtime_error("Single-credit scores are unavailable.");
        auto board = parse_replay_board(body);
        try {
            fs::create_directories(cache.parent_path());
            write_settings_file(cache, body);
        } catch (const std::exception&) {
            board.notice = "Scores loaded. Could not save this page for offline viewing.";
        }
        return board;
    } catch (const std::exception& error) {
        std::ifstream file(cache, std::ios::binary | std::ios::ate);
        auto size = file.tellg();
        if (size <= 0 || size > limit) throw;
        std::string body(static_cast<size_t>(size), '\0');
        file.seekg(0);
        if (!file.read(body.data(), size)) throw;
        if (body.compare(0, 5, "TDS6\t") != 0 && body.compare(0, 5, "TDS5\t") != 0 && (difficulty || body.compare(0, 5, "TDS4\t") != 0)) throw std::runtime_error("Single-credit scores are unavailable.");
        auto board = parse_replay_board(body);
        board.notice = std::string(error.what()) + " Showing saved scores.";
        return board;
    }
}

fs::path online_replay_path(const OnlineRun& run, const fs::path& home) {
    return home / "replays" / "online" / run.id / ("Online - " + run.title() + ".tdr");
}

ReplayTransfer save_online_run(OnlineRun run, fs::path home) {
    fs::path staging;
    try {
        if (!valid_id(run.id)) throw std::runtime_error("Invalid online replay ID.");
        auto path = online_replay_path(run, home);
        if (fs::is_regular_file(path)) {
            try {
                terra_replay::read(path);
                return {{}, {}, {}, path};
            } catch (const std::runtime_error&) {
                // Replace a damaged copy only after validating a fresh download.
            }
        }
        auto result = fetch_online(prefix + run.id, home);
        if (result.download.empty()) return result;
        staging = result.download.parent_path();
        fs::create_directories(path.parent_path());
        fs::rename(result.download, path);
        std::error_code ignored;
        fs::remove(staging, ignored);
        return {{}, {}, {}, path};
    } catch (const std::exception& e) {
        std::error_code ignored;
        if (!staging.empty()) fs::remove_all(staging, ignored);
        return {{}, e.what(), {}, {}};
    }
}
}
