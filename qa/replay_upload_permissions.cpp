// Exercise the launcher's real upload boundary without opening a network connection.
#include "../setup/preferences.h"
#include "../setup/replay_online.h"
#include "../setup/system_curl.h"
#include "../src/replay.h"
#include <algorithm>
#include <iostream>

namespace fs = std::filesystem;
static std::vector<std::string> curl_args;

namespace setup {
SDL_Process *start_curl(const char *const *args, bool) {
    for (; *args; ++args) curl_args.emplace_back(*args);
    return nullptr;
}
int curl_exit_code(SDL_Process *, int status) { return status; }
}

int main() {
    const auto dir = fs::temp_directory_path() / ("terra-upload-test-" + std::to_string(SDL_GetPerformanceCounter()));
    if (!fs::create_directory(dir)) return 1;
    int result = 0;
    try {
        const auto replay = dir / "run.tdr", settings = dir / "settings.ini";
        terra_replay::Tape run;
        run.fields = 60;
        terra_replay::write(replay, run);
        auto check = [&](std::string pilot, bool allowed) {
            curl_args.clear();
            auto response = setup::share_online(replay, pilot, settings);
            if (!allowed) {
                if (!curl_args.empty() || response.error.find("uploads are off") == std::string::npos)
                    throw std::runtime_error("Disabled upload reached the transport or gave the wrong reason");
            } else {
                const auto contains = [&](const std::string &arg) {
                    return std::find(curl_args.begin(), curl_args.end(), arg) != curl_args.end();
                };
                if (!contains("--data-binary") || !contains("X-Terra-Pilot: " + pilot))
                    throw std::runtime_error("Explicit upload did not send the selected replay and pilot");
            }
        };
        check("", false);
        setup::write_settings_file(settings, "[replays]\npilot = Old name\n");
        check("Old name", false);
        setup::write_settings_file(settings, "[online]\nleaderboards = true\nscore_uploads = true\n");
        check("", false);
        check("Pilot", false);
        setup::write_settings_file(settings, "[online]\nreplay_uploads = true\nscore_uploads = false\n");
        check("", true);
        check("Pilot", false);
        setup::write_settings_file(settings, "[online]\nreplay_uploads = true\nscore_uploads = true\n");
        check("Pilot", true);
        run.assisted_input = true;
        terra_replay::write(replay, run);
        terra_replay::write(replay, terra_replay::read(replay)); // local import/export round trip
        curl_args.clear();
        if (!terra_replay::read(replay).assisted_input ||
            setup::share_online(replay, "Pilot", settings).error.find("local playback only") == std::string::npos ||
            !curl_args.empty()) throw std::runtime_error("Automated recording reached the upload transport");
        run.assisted_input = false;
        terra_replay::write(replay, run);
        setup::write_settings_file(settings, "[online]\nreplay_uploads = false\nscore_uploads = true\n");
        check("Pilot", false);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    fs::remove_all(dir);
    return result;
}
