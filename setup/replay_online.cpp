#include "replay_online.h"
#include "system_curl.h"
#include "preferences.h"
#include "../src/replay.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <memory>

namespace setup {
namespace {
namespace fs = std::filesystem;
const std::string prefix = std::string(replay_server) + "/r/";
bool valid_id(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}
std::string transfer(std::vector<std::string> options, size_t limit) {
    std::vector<std::string> arguments{system_curl(), "--disable", "--silent", "--proto", "=https",
        "--connect-timeout", "8", "--max-time", "90", "--max-filesize", std::to_string(limit),
        "--write-out", "%{http_code}"};
    arguments.insert(arguments.end(), options.begin(), options.end());
    std::vector<const char*> argv;
    for (const auto& arg : arguments) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(start_curl(argv.data(), true), SDL_DestroyProcess);
    if (!process) throw std::runtime_error("Cannot start curl. Install curl to use replay links.");
    int status = -1;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> output(SDL_ReadProcess(process.get(), &size, &status), SDL_free);
    if (curl_exit_code(process.get(), status) || !output || size < 3 || size > limit + 3)
        throw std::runtime_error("Could not reach the replay server. Please try again.");
    std::string result(static_cast<const char*>(output.get()), size);
    auto http = result.substr(size - 3);
    result.resize(size - 3);
    if (http == "429") throw std::runtime_error("Too many uploads. Try again in a minute.");
    if (http == "404") throw std::runtime_error("This replay link could not be found.");
    if (http != "200") {
        if ((http == "400" || http == "409" || http == "422") && result.size() <= 200) throw std::runtime_error(result);
        throw std::runtime_error("Replay server returned HTTP " + http + ".");
    }
    return result;
}
}
ReplayTransfer share_online(fs::path path, std::string pilot, fs::path settings_file) {
    try {
        terra_replay::read(path);
        if (pilot.size() > 20 || pilot.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") != pilot.npos)
            throw std::runtime_error("Use letters, numbers, spaces, dots, underscores or hyphens for your pilot name.");
        const Preferences settings(settings_file);
        if (!settings.online_enabled("replay_uploads"))
            throw std::runtime_error("Replay uploads are off in Experimental.");
        if (!pilot.empty() && !settings.online_enabled("score_uploads"))
            throw std::runtime_error("Score uploads are off in Experimental.");
        const auto id = transfer({"--header", "Content-Type: application/octet-stream", "--header",
                                  "X-Terra-Pilot: " + pilot, "--data-binary", "@" + path.u8string(),
                                  std::string(replay_server) + "/api/replays"}, 2048);
        if (!valid_id(id)) throw std::runtime_error("The server returned an invalid replay link.");
        return {prefix + id, {}, {}};
    } catch (const std::exception& e) { return {{}, e.what(), {}}; }
}
ReplayTransfer fetch_online(std::string link, fs::path home) {
    fs::path folder;
    try {
        if (link.compare(0, prefix.size(), prefix) != 0)
            throw std::runtime_error("Copy a replay service replay link, then choose Import copied link.");
        auto id = link.substr(prefix.size());
        if (id.size() == 36 && id.substr(32) == ".tdr") id.resize(32);
        if (!valid_id(id)) throw std::runtime_error("The copied replay link is incomplete.");
        auto data = transfer({prefix + id + ".tdr"}, 14 + 9ull * (terra_replay::max_fields + 1));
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
}
