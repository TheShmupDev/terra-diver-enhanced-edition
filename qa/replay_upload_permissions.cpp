// Exercise the launcher's real upload boundary without opening a network connection.
#include "../setup/preferences.h"
#include "../setup/replay_online.h"
#include "../setup/system_curl.h"
#include "../src/replay.h"
#include <algorithm>
#include <iostream>

namespace fs = std::filesystem;
static std::vector<std::string> curl_args;
static const char* program;
static const char* mock_response;

namespace setup {
SDL_Process *start_curl(const char *const *args, bool) {
    for (; *args; ++args) curl_args.emplace_back(*args);
    if (!mock_response) return nullptr;
    const char* reply[] = {program, "--mock-http", mock_response, nullptr};
    return SDL_CreateProcess(reply, true);
}
int curl_exit_code(SDL_Process *, int status) { return status; }
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--mock-http") {
        std::cout << argv[2];
        return 0;
    }
    program = argv[0];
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

        using namespace terra_replay;
        const std::string enabled = "[online]\nscore_uploads=true\nreplay_uploads=true\nboard_name=Pilot\nautomatic_scores=";
        setup::write_settings_file(settings, enabled + "123\n");
        score_queue = setup::Preferences(settings).score_queue();
        fs::create_directories(score_queue);
        tape.arcade = true;
        observe_score(1, 0x0602, 999999, 1, 0x0400); // attract mode
        queue_score(2);
        if (!fs::is_empty(score_queue)) throw std::runtime_error("Attract mode submitted a recording");
        observe_score(3, 0x0200, 0, 0, 0x0800);
        observe_score(4, 0x0200, 0, 0, 0);
        observe_score(5, 0x0a02, 0, 1, 0);
        observe_score(6, 0x0602, 1234, 1, 0x0400);
        observe_score(7, 0x0702, 0, 0, 0);
        auto pending = fs::directory_iterator(score_queue)->path() / "run.tdr";
        if (read(pending).fields != 7) throw std::runtime_error("Rankings did not queue the finished run");
        tape.fields = 9;
        finish_recording();
        if (std::distance(fs::directory_iterator(score_queue), fs::directory_iterator()) != 1)
            throw std::runtime_error("Quit duplicated a queued highscore");
        mock_response = "busy503";
        auto failed = setup::submit_pending_score(pending, settings);
        if (!failed.retry || !fs::exists(pending)) throw std::runtime_error("Temporary outage lost a highscore");
        curl_args.clear();
        mock_response = "0123456789abcdef0123456789abcdef200";
        auto sent = setup::submit_pending_score(pending, settings);
        if (sent.link.empty() || fs::exists(pending) ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Pilot: Pilot") == curl_args.end())
            throw std::runtime_error("Automatic retry did not submit once with the configured name");
        observe_score(10, 0x0202, 0, 0, 0x0800);
        observe_score(11, 0x0a02, 0, 1, 0);
        observe_score(12, 0x0602, 5678, 1, 0x0400);
        tape.fields = 13;
        finish_recording();
        pending = fs::directory_iterator(score_queue)->path() / "run.tdr";
        if (read(pending).fields != 13) throw std::runtime_error("Quit lost the next highscore");
        setup::write_settings_file(settings, enabled + "off\n");
        curl_args.clear();
        if (setup::submit_pending_score(pending, settings).error.empty() || !curl_args.empty())
            throw std::runtime_error("Opting out allowed an old pending submission");
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    fs::remove_all(dir);
    return result;
}
