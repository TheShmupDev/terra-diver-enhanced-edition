#include "release_version.h"
// Exercise the launcher's real upload boundary without opening a network connection.
#include "../setup/preferences.h"
#include "../src/desktop/leaderboard_card.h"
#include "../setup/leaderboard_compact.h"
#include "../setup/replay_online.h"
#include "../setup/replay_transport.h"
#include "../setup/system_curl.h"
#include "../src/replay.h"
#include <algorithm>
#include <deque>
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace fs = std::filesystem;
static std::vector<std::string> curl_args;
static const char* program;
static const char* mock_response;
static std::deque<std::string> scripted_replies;

namespace setup {
SDL_Process *start_curl(const char *const *args, bool) {
    for (; *args; ++args) curl_args.emplace_back(*args);
    std::string queued;
    if (!scripted_replies.empty()) { queued=std::move(scripted_replies.front()); scripted_replies.pop_front(); }
    const char* response=queued.empty() ? mock_response : queued.c_str();
    if (!response) return nullptr;
    const char* reply[] = {program, "--mock-http", response, nullptr};
    return SDL_CreateProcess(reply, true);
}
int curl_exit_code(SDL_Process *, int status) { return status; }
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--mock-http") {
#ifdef _WIN32
        _setmode(_fileno(stdout), _O_BINARY);
#endif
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
        // Exercise native creation against a completely local, scripted transport.
        const auto native=dir/"native-retry";
        fs::create_directories(native);
        const auto token_for=[](const char* code) { return std::string(code)+"\n"+std::string(64,'c')+"200"; };
        const auto native_id=std::string(32,'d');
        const auto reply_for=[&](const char* name) { return native_id+"\n"+name+"200"; };
        scripted_replies={token_for("ABCD2345")}; // Request starts, but Create response is lost.
        try {
            setup::create_native_pilot(native,"First Native");
            throw std::runtime_error("Loss of response claimed native success");
        } catch (const setup::PilotCreateError& error) {
            if (error.issue != setup::PilotCreateIssue::Connection) throw;
        }
        const auto receipt=[&](const fs::path& home,const char* key) {
            return setup::Preferences(home/"pilot.ini").get(setup::native_pilot_section,key,"");
        };
        if (receipt(native,"code")!="ABCD2345" || receipt(native,"attempted_name")!="First Native" ||
            fs::exists(native/"settings.ini")) throw std::runtime_error("Lost response lost its receipt or affected sharing");
        bool rejected_changed_name=false;
        curl_args.clear();
        try { setup::create_native_pilot(native,"Different Native"); }
        catch (const std::runtime_error&) { rejected_changed_name=true; }
        if (!rejected_changed_name || !curl_args.empty()) throw std::runtime_error("Unknown result allowed a different native creation");
        scripted_replies={reply_for("First Native")};
        const auto created=setup::create_native_pilot(native,"First Native");
        const auto has=[&](std::string value) { return std::find(curl_args.begin(),curl_args.end(),value)!=curl_args.end(); };
        if (created.id!=native_id || created.code!="ABCD2345" || created.name!="First Native" || fs::exists(native/"settings.ini") ||
            !has(std::string(setup::replay_server)+"/api/pilot/device/create") || has(std::string(setup::replay_server)+"/api/pilot/device/start") ||
            !has("@"+(native/"pilot-devices"/"ABCD2345"/"authorization").u8string()) || !has("{\"name\":\"First Native\"}"))
            throw std::runtime_error("Retry did not preserve the original grant or the native request contract");
        for (const auto& arg : curl_args) if (arg.find(std::string(64,'c'))!=arg.npos || arg.find("Origin:")!=arg.npos)
            throw std::runtime_error("Native request leaked a secret or looked like browser traffic");
        const auto pending_legacy=dir/"legacy-inert";
        fs::create_directories(pending_legacy);
        setup::write_settings_file(pending_legacy/"pilot.ini","[pilot]\npending=ABCD2348\n");
        scripted_replies={token_for("ABCD2349"),reply_for("New Native")};
        const auto new_native=setup::create_native_pilot(pending_legacy,"New Native");
        if (new_native.code!="ABCD2349" || new_native.id!=native_id ||
            setup::Preferences(pending_legacy/"pilot.ini").get("pilot","pending","")!="ABCD2348" ||
            fs::exists(pending_legacy/"settings.ini"))
            throw std::runtime_error("Old pending link prevented isolated native creation or was changed");
        const auto reserve=dir/"native-reserved";
        fs::create_directories(reserve);
        scripted_replies={token_for("ABCD2346"),"That name is reserved. Sign in to your pilot or choose another name.409"};
        bool rejected_reserved=false;
        try { setup::create_native_pilot(reserve,"Reserved"); }
        catch (const std::runtime_error& error) { rejected_reserved=std::string(error.what()).find("name is taken")!=std::string::npos; }
        if (!rejected_reserved || !receipt(reserve,"attempted_name").empty() || receipt(reserve,"code")!="ABCD2346")
            throw std::runtime_error("Reserved name conflict didn't safely allow a fresh name without granting ownership");
        scripted_replies={reply_for("Different Native")};
        const auto different=setup::create_native_pilot(reserve,"Different Native");
        if (different.code!="ABCD2346" || different.name!="Different Native" || fs::exists(reserve/"settings.ini"))
            throw std::runtime_error("Editing a reserved name changed permission or device identity");
        const auto expired=dir/"native-expired";
        fs::create_directories(expired);
        scripted_replies={token_for("ABCD2347"),"Start a new pilot creation in the launcher.401"};
        bool rejected_expired=false;
        try { setup::create_native_pilot(expired,"Expired Pilot"); }
        catch (const std::runtime_error&) { rejected_expired=true; }
        if (!rejected_expired || !receipt(expired,"code").empty() || !receipt(expired,"attempted_name").empty())
            throw std::runtime_error("Expired grant did not reset safely");
        const auto owner_profile=dir/"native-existing-owner";
        fs::create_directories(owner_profile);
        setup::write_settings_file(owner_profile/"pilot.ini","[pilot]\nid="+native_id+"\n");
        bool rejected_existing=false;
        curl_args.clear();
        try { setup::create_native_pilot(owner_profile,"Not A Takeover"); }
        catch (const std::runtime_error&) { rejected_existing=true; }
        if (!rejected_existing || !curl_args.empty()) throw std::runtime_error("Existing pilot identity could be replaced");
        auto filtered = setup::parse_replay_board("TDS4\t0\n9\t0123456789abcdef0123456789abcdef\tPilot\t800\tToryu - Slowdown off\n");
        if (filtered.runs.size() != 1 || filtered.runs.front().place != "9" ||
            filtered.runs.front().details.find("Slowdown off") == std::string::npos)
            throw std::runtime_error("Filtered leaderboard lost the edition rank or timing");
        const auto pending_board = setup::parse_replay_board("TDS6\t0\n1\t0\t1\t0123456789abcdef0123456789abcdef\tPilot\t1,234\tST-V Arcade\n");
        if (pending_board.runs.size() != 1 || !pending_board.runs.front().unverified)
            throw std::runtime_error("Provisional score lost its unverified label");
        const auto stage_board = setup::parse_replay_board(
            "TDS7\t0\n1\t2\t0\t6\t0123456789abcdef0123456789abcdef\tPilot\t1,234\tST-V Arcade\n");
        if (stage_board.runs.size() != 1 || stage_board.runs.front().stage != 6 ||
            pending_board.runs.front().stage != 0 || stage_board.runs.front().score != "1,234")
            throw std::runtime_error("Stage-aware and older leaderboard formats must both work");

        using setup::BoardEdition;
        static_assert(setup::difficulty_for_request(setup::standard_difficulty_choice,0)==4);
        static_assert(setup::difficulty_for_request(1,0)==0);
        static_assert(setup::difficulty_for_request(0,0)==-1);
        static_assert(setup::transfer_difficulty_choice(5,0,2)==5);
        static_assert(setup::transfer_difficulty_choice(5,2,0)==5);
        static_assert(setup::transfer_difficulty_choice(4,1,2)==5);
        static_assert(setup::transfer_difficulty_choice(1,2,0)==1);
        static_assert(setup::transfer_difficulty_choice(8,1,0)==9);
        static_assert(setup::transfer_difficulty_choice(9,0,2)==0); // Arcade 8 doesn't become Saturn 8.
        static_assert(setup::transfer_difficulty_choice(1,0,1)==0); // Saturn 1 doesn't become Arcade 1.
        static constexpr auto merged =
            "TDS8\t1\n"
            "1\t2\t0\t3\t0123456789abcdef0123456789abcdef\tSame pilot\t1,234\tsaturn\tDifficulty 5 - Slowdown off\n"
            "2\t1\t0\t2\t1123456789abcdef0123456789abcdef\tSame pilot\t1,234\tarcade\tDifficulty 4 - Slowdown on\n"
            "3\t1\t1\t0\t-\tProvisional\t600\tarcade\tDifficulty 4\n200";
        const auto merged_home = dir / "merged";
        mock_response = merged;
        curl_args.clear();
        const auto standard = setup::fetch_top_ten(merged_home, "all", "on");
        if (curl_args.back().find("&edition=all&board=combined&settings=all&scoring_fixes=on&difficulty=4&page=1")==std::string::npos ||
            standard.runs.size()!=3 || !standard.more ||
            standard.runs[0].edition!=BoardEdition::Saturn || standard.runs[1].edition!=BoardEdition::Arcade ||
            standard.runs[0].id==standard.runs[1].id || !standard.runs[2].unverified || !standard.runs[2].id.empty())
            throw std::runtime_error("Combined standard board lost wire contract or stable row identity");
        auto reject_combined = [&](int difficulty) {
            try { setup::fetch_replay_board(1,merged_home,"all","all",difficulty,"off"); }
            catch (const std::runtime_error& e) {
                if (std::string(e.what()).find("All editions is unavailable")!=std::string::npos) return;
            }
            throw std::runtime_error("All accepted an unsupported/incorrect edition payload");
        };
        mock_response = "TDS7\t0\n200";
        reject_combined(-1);
        mock_response = "TDS8\t0\n1\t2\t0\t3\t0123456789abcdef0123456789abcdef\tSame pilot\t1,234\tunknown\tDifficulty 5\n200";
        reject_combined(0);
        mock_response = merged;
        setup::fetch_replay_board(2,merged_home,"all","no-slowdown",0,"off");
        if (curl_args.back().find("difficulty=0&page=2")==std::string::npos)
            throw std::runtime_error("Saturn-only low bucket was changed into Any");
        setup::fetch_replay_board(1,merged_home,"all","all",-1,"off");
        if (curl_args.back().find("difficulty=all&page=1")==std::string::npos)
            throw std::runtime_error("Explicit Any was changed into Standard");
        mock_response = nullptr;
        if (!setup::fetch_top_ten(merged_home,"all","on").from_cache)
            throw std::runtime_error("Lost last genuine merged board cache");
        std::vector<setup::CompactScore> rows;
        const std::string compact = "TDC7\n1234\t2\t0\t1\t5\t0\t3\t0\t0123456789abcdef0123456789abcdef\tsaturn\tSame pilot\n"
                                    "1234\t1\t1\t2\t4\t0\t2\t0\t1123456789abcdef0123456789abcdef\tarcade\tSame pilot\n"
                                    "600\t1\t1\t3\t4\t1\t0\t0\t-\tarcade\tProvisional\n";
        if (!setup::read_compact_board(compact, rows,0) || rows.size()!=3 ||
            rows[0].edition!=BoardEdition::Saturn || rows[0].level!=5 ||
            rows[1].edition!=BoardEdition::Arcade || rows[1].level!=4 ||
            rows[0].replay==rows[1].replay || !rows[2].replay.empty() || !rows[2].pending ||
            setup::read_compact_board("TDC6\n",rows,0) || rows.size()!=3)
            throw std::runtime_error("In-game merged board lost raw levels/stable replay identity or allowed old-format substitution");
        if (!setup::read_compact_board("TDC6\n1234\t2\t0\t1\t5\t0\t3\t0\t0123456789abcdef0123456789abcdef\tPilot\n",rows,2) ||
            rows.size()!=1 || rows.front().edition!=BoardEdition::Saturn)
            throw std::runtime_error("Legacy Saturn direct board no longer supplies correct replay edition");
        std::string scores = "TDS6\t0\n";
        for (int rank = 1; rank <= 12; ++rank)
            scores += std::to_string(rank) + "\t1\t0\t0123456789abcdef0123456789abcdef\tPilot " +
                      std::to_string(rank) + "\t100\tToryu\n";
        scores += "200";
        for (const std::string edition : {"enhanced", "stv", "saturn"}) {
            curl_args.clear();
            mock_response = scores.c_str();
            const auto board = setup::fetch_top_ten(dir, edition);
            const auto filters = edition == "enhanced" ? "&settings=bonus-step&settings=bonus-cap&settings=bomb-stock" : "&settings=all";
            if (curl_args.back().find("&pending=1&stages=1&edition=" + edition + filters + "&difficulty=all&page=1") == std::string::npos ||
                board.from_cache || board.runs.size() != 10 || board.runs.back().place != "10")
                throw std::runtime_error("Top ten did not match the website's edition defaults or row limit");
            mock_response = nullptr;
            const auto offline = setup::fetch_top_ten(dir, edition);
            if (!offline.from_cache || offline.runs.size() != 10)
                throw std::runtime_error("Lost cached top ten");
        }
        static constexpr auto stock = "TDS7\t0\n1\t2\t0\t4\t0123456789abcdef0123456789abcdef\tPilot\t500\tShiden · Scoring fixes off\n200";
        static constexpr auto fixed = "TDS7\t0\n1\t2\t0\t4\t0123456789abcdef0123456789abcdef\tPilot\t800\tShiden · Scoring fixes on\n200";
        for (const std::string edition : {"arcade", "saturn"}) {
            mock_response = stock;
            const auto off = setup::fetch_top_ten(dir, edition, "off");
            mock_response = fixed;
            const auto on = setup::fetch_top_ten(dir, edition, "on");
            if (off.runs.front().score != "500" || on.runs.front().score != "800" ||
                curl_args.back().find("&edition=" + edition + "&settings=all&scoring_fixes=on") == std::string::npos)
                throw std::runtime_error("Launcher did not request separate mode boards");
            mock_response = nullptr;
            if (setup::fetch_top_ten(dir, edition, "off").runs.front().score != "500" ||
                setup::fetch_top_ten(dir, edition, "on").runs.front().score != "800")
                throw std::runtime_error("Fixed and stock cached scores were mixed");
        }
        const std::string scoped = "TDC7\n1234\t2\t0\t1\t5\t0\t3\t0\t0123456789abcdef0123456789abcdef\tsaturn\tPilot\n";
        if (!setup::read_compact_board(scoped,rows,2) || setup::read_compact_board(scoped,rows,1))
            throw std::runtime_error("A filtered compact board crossed editions");
        // Verify every raw level, including Saturn 1 (bucket 0 on All) and Arcade 8.
        for (const std::string edition : {"arcade", "saturn"}) {
            for (unsigned level = 1; level <= 8; ++level) for (const int mask : {0, 3, 7}) {
                const auto reply = "TDS8\t0\n1\t2\t0\t1\t0123456789abcdef0123456789abcdef\tPilot\t800\t" +
                                   edition + "\tShiden · Difficulty " + std::to_string(level) + "\n200";
                mock_response = reply.c_str();
                const auto estimate = setup::load_rank_estimate(edition, "pilot", level, mask);
                const auto path = curl_args.back();
                if (estimate.entries.size() != 1 || estimate.personal_best() != 800 ||
                    path.find("&edition=" + edition + "&board=combined&settings=all&scoring_fixes=" +
                              (mask ? "on" : "off") + "&difficulty=" + std::to_string(level) +
                              "&verification=verified&page=1") == std::string::npos ||
                    path.find("scoring_mask=") != std::string::npos || path.find("pending=1") != std::string::npos ||
                    std::find(curl_args.begin(), curl_args.end(), "Cache-Control: no-cache") == curl_args.end())
                    throw std::runtime_error("Projection did not load the verified difficulty and scoring category");
            }
        }
        std::string first_page = "TDS8\t1\n";
        for (int place = 1; place <= 100; ++place)
            first_page += std::to_string(place) + "\t1\t0\t1\t11111111111111111111111111111111\tRival " +
                          std::to_string(place) + "\t4,000,000\tsaturn\tToryu\n";
        scripted_replies = {first_page + "200",
            "TDS8\t0\n101\t2\t0\t1\t22222222222222222222222222222222\tMy Pilot\t123,400\tsaturn\tShiden\n200"};
        if (setup::load_rank_estimate("saturn", "my pilot", 5, 0).personal_best() != 123400 ||
            curl_args.back().find("&difficulty=5&verification=verified&page=2") == std::string::npos)
            throw std::runtime_error("HUD missed the pilot's verified score beyond page one");
        mock_response = "TDS8\t0\n1\t1\t0\t1\t11111111111111111111111111111111\tOther\t8,000,000\tarcade\tToryu\n200";
        if (setup::load_rank_estimate("arcade", "my pilot", 1, 0).personal_best())
            throw std::runtime_error("HUD used a rival's score for an unranked pilot");
        mock_response = nullptr;
        const auto profile_file = dir / "profile.ini";
        setup::Preferences fresh(profile_file);
        fresh.initialize_leaderboard_defaults();
        if (!fresh.leaderboard_name().empty() || !fresh.score_queue().empty() ||
            fresh.online_enabled("score_uploads") || fresh.online_enabled("replay_uploads") ||
            fresh.get("online", "leaderboard_onboarding", "") != "offer")
            throw std::runtime_error("Fresh profiles must offer opt-in without enabling uploads");
        const auto skip_file = dir / "skipped.ini";
        setup::Preferences skipped(skip_file);
        skipped.initialize_leaderboard_defaults();
        skipped.set("online", "leaderboard_onboarding", "skipped");
        skipped.save();
        setup::Preferences skipped_again(skip_file);
        skipped_again.initialize_leaderboard_defaults();
        if (skipped_again.get("online", "leaderboard_onboarding", "") != "skipped" ||
            !skipped_again.score_queue().empty() || skipped_again.online_enabled("replay_uploads"))
            throw std::runtime_error("Skipping must stay hidden and leave uploads off across launches");
        for (const std::string invalid : {"", "   ", "Pilot@home", "123456789012345678901"}) {
            try { fresh.save_leaderboard_profile(true, invalid); }
            catch (const std::runtime_error&) { continue; }
            throw std::runtime_error("Setup accepted an invalid public name");
        }
        fresh.save_leaderboard_profile(true, "First Pilot");
        const auto first_queue = fresh.score_queue();
        if (!fs::is_directory(first_queue) || !fresh.get("online", "leaderboards", "").empty() ||
            fresh.get("online", "leaderboard_onboarding", "") != "joined")
            throw std::runtime_error("Expected an upload queue without the retired leaderboard display preference");
        setup::Preferences reopened(profile_file);
        reopened.initialize_leaderboard_defaults();
        if (reopened.score_queue() != first_queue || reopened.leaderboard_name() != "First Pilot")
            throw std::runtime_error("Relaunch changed the existing leaderboard profile");
        reopened.save_leaderboard_profile(true, "New Pilot");
        setup::Preferences renamed(profile_file);
        if (renamed.leaderboard_name() != "New Pilot" || renamed.score_queue() != first_queue)
            throw std::runtime_error("Renaming must persist and preserve pending submissions");
        const std::string owner = "0123456789abcdef0123456789abcdef";
        const std::string token(64, 'e');
        const auto pairing = "ABCDEFGH\n" + token + "200";
        mock_response = pairing.c_str();
        const auto link = setup::start_pilot_device(dir);
        if (link.code != "ABCDEFGH") throw std::runtime_error("Missing launcher code");
        mock_response = "pending200";
        if (!setup::check_pilot_link(dir, link.code).id.empty()) throw std::runtime_error("Unapproved device linked");
        const auto approved = owner + "\nNew Pilot200";
        mock_response = approved.c_str();
        curl_args.clear();
        const auto identity = setup::check_pilot_link(dir, link.code);
        if (identity.id != owner || identity.name != "New Pilot") throw std::runtime_error("Lost approved identity");
        for (const auto& arg : curl_args)
            if (arg.find(token) != std::string::npos) throw std::runtime_error("Device secret appeared in process arguments");
        mock_response = "expired401";
        if (!setup::check_pilot_link(dir, link.code).expired) throw std::runtime_error("Revoked device still linked");
        setup::write_settings_file(dir / "pilot.ini", "[pilot]\nid=" + owner + "\ndevice=ABCDEFGH\n");
        auto pending_dir = first_queue / "pending";
        fs::create_directories(pending_dir);
        fs::copy_file(replay, pending_dir / "run.tdr");
        mock_response = "0123456789abcdef0123456789abcdef200";
        if (setup::submit_pending_score(pending_dir / "run.tdr", profile_file).link.empty() ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Pilot: New Pilot") == curl_args.end())
            throw std::runtime_error("Pending replay did not use the updated public name");
        renamed.save_leaderboard_profile(false, "New Pilot");
        setup::Preferences opted_out(profile_file);
        opted_out.initialize_leaderboard_defaults();
        if (!opted_out.score_queue().empty() ||
            opted_out.online_enabled("replay_uploads") || opted_out.online_enabled("score_uploads") ||
            opted_out.leaderboard_name() != "New Pilot")
            throw std::runtime_error("Opt-out or saved name did not survive relaunch");
        opted_out.save_leaderboard_profile(true, "New Pilot");
        if (opted_out.score_queue().empty() || opted_out.score_queue() == first_queue)
            throw std::runtime_error("Opting back in must exclude abandoned uploads");
        setup::write_settings_file(profile_file, "[online]\nreplay_uploads=false\nboard_name=\n[replays]\npilot=Old Pilot\n");
        setup::Preferences legacy(profile_file);
        legacy.initialize_leaderboard_defaults();
        if (!legacy.score_queue().empty() || legacy.leaderboard_name() != "Old Pilot")
            throw std::runtime_error("Setup lost the existing opt-out or pilot name");
        legacy.save_leaderboard_profile(false, "");
        if (!legacy.leaderboard_name().empty() || !legacy.score_queue().empty())
            throw std::runtime_error("Local play must allow an empty name");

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
#ifdef _WIN32
        _putenv_s("TERRA_GAME_VERSION", "0.4.1");
#else
        setenv("TERRA_GAME_VERSION", "0.4.1", 1);
#endif
        tape.arcade = true;
        observe_score(1, 0x0602, 999999, 1, 0x0400); // attract mode
        queue_score(2);
        if (!fs::is_empty(score_queue)) throw std::runtime_error("Attract mode submitted a recording");
        observe_score(3, 0x0200, 0, 0, 0x0800);
        observe_score(4, 0x0200, 0, 0, 0);
        observe_score(5, 0x0a02, 0, 1, 0);
        observe_score(6, 0x0602, 1234, 1, 0x0400, 0, false, 6);
        observe_score(7, 0x0602, 1234, 1, 0, 0, true); // Last life, still in combat.
        observe_score(8, 0x0602, 999999, 1, 0x0400); // Continued score.
        if (best_score != 1234) throw std::runtime_error("Counted post-continue points");
        auto pending = fs::directory_iterator(score_queue)->path() / "run.tdr";
        if (new_local_difficulty != 7 || reported_difficulty(pending) != 7 || new_local_score != 1234 || reported_score(pending) != 1234 || new_local_ship != 1 || reported_ship(pending) != 1 || recorded_version(pending) != "0.4.1")
            throw std::runtime_error("Missing pre-upload score at the end of a credit");
        if (!new_local_arcade || new_local_enhanced || new_local_rules)
            throw std::runtime_error("Live toast metadata was not snapshotted from the recorded run");
        if (read(pending).fields != 7) throw std::runtime_error("Final death did not queue the finished credit");
        tape.fields = 9;
        finish_recording();
        if (std::distance(fs::directory_iterator(score_queue), fs::directory_iterator()) != 1)
            throw std::runtime_error("Quit duplicated a queued highscore");
        mock_response = "revoked401";
        if (!setup::submit_pending_score(pending, settings).retry || !fs::exists(pending))
            throw std::runtime_error("Revocation discarded an earned score");
        mock_response = "busy503";
        auto failed = setup::submit_pending_score(pending, settings);
        if (!failed.retry || !fs::exists(pending)) throw std::runtime_error("Temporary outage lost a highscore");
        curl_args.clear();
        mock_response = "0123456789abcdef0123456789abcdef200";
        auto sent = setup::submit_pending_score(pending, settings);
        if (sent.link.empty() || fs::exists(pending) ||
            std::find(curl_args.begin(), curl_args.end(), std::string("X-Terra-Upload-Version: ") + terra_version) == curl_args.end() ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Game-Version: 0.4.1") == curl_args.end() ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Reported-Ship: 1") == curl_args.end() ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Reported-Score: 1234") == curl_args.end() ||
            std::find(curl_args.begin(), curl_args.end(), "X-Terra-Pilot: Pilot") == curl_args.end())
            throw std::runtime_error("Automatic retry did not submit once with the configured name");
        if (fs::exists(dir / "score-receipts"))
            throw std::runtime_error("Upload queued a second leaderboard notification");
        using score_notice::Icon;
        mock_response = "TDS8\t0\n"
            "1\t2\t0\t1\t11111111111111111111111111111111\tRival\t5,000\tarcade\tShiden\n"
            "2\t1\t0\t1\t22222222222222222222222222222222\tOther\t4,000\tarcade\tToryu\n"
            "3\t1\t0\t1\t33333333333333333333333333333333\tPILOT\t3,000\tarcade\tToryu\n"
            "4\t2\t0\t1\t44444444444444444444444444444444\tFourth\t2,000\tarcade\tShiden\n200";
        const auto estimate = setup::load_rank_estimate("arcade", "pilot", 4, 0);
        auto check_card = [](score_notice::Notice notice, std::string_view score, std::string_view rank,
                             std::string_view movement, Icon icon) {
            const auto received = score_notice::decode(score_notice::encode(notice));
            const auto card = score_notice::present(received.icon, received.text);
            const auto heading = icon == Icon::Gain ? "NEW BEST!" : rank == "RANK N/A" ? "YOUR SCORE" : "LEADERBOARD";
            if (received.icon != icon || card.heading != heading || card.number != score ||
                card.rank != rank || card.details != movement)
                throw std::runtime_error("Incorrect leaderboard result: " + received.text);
        };
        // A tied rival stays ahead. Even at the same rank a better score is a record.
        // Lower and tied credits keep their own total and show the pilot's standing.
        check_card(estimate.project(4000, 1), "4,000", "#3", "", Icon::Gain);
        check_card(estimate.project(3000, 2), "3,000", "STILL #3", "", Icon::Place);
        check_card(estimate.project(1000, 3), "1,000", "STILL #3", "", Icon::Place);
        check_card(estimate.project(6000, 4), "6,000", "#1", "+2", Icon::Gain);
        check_card(estimate.project(4500, 3), "4,500", "#2", "+1", Icon::Gain);
        check_card({Icon::Place, "284,000 points\n#8 · Projected if verified"}, "284,000", "#8", "", Icon::Place);
        const auto retained = score_notice::not_personal_best(284000, 8);
        if (score_notice::placement_line(score_notice::present(retained.icon, retained.text)) != "STILL #8")
            throw std::runtime_error("Lost current leaderboard place");
        const auto gain = estimate.project(6000, 1);
        if (score_notice::placement_line(score_notice::present(gain.icon, gain.text)) != "EST. #1 +2")
            throw std::runtime_error("Lost projected leaderboard gain");
        check_card(estimate.project(UINT32_MAX, 0), "4,294,967,295", "RANK N/A", "", Icon::Place);

        // Exercise the shared native renderer without embedding game artwork.
        score_notice::HudFont tiles;
        tiles.fill(0xdd);
        for (const auto& notice : {retained, score_notice::result(1284600, 3, 8), score_notice::result(UINT32_MAX)}) {
            const auto card = score_notice::present(notice.icon, notice.text);
            bool title = false, total = false, standing = false;
            score_notice::draw_card(card, tiles, [&](int x, int y, int w, int h, uint32_t) {
                if (x < 0 || x+w > score_notice::card_width(card) || y < 0 || y+h > score_notice::card_height)
                    throw std::runtime_error("Score notice drew outside its bounds");
                if (w != h || w > 2) return;
                title |= y < 14;
                total |= y >= 14 && y < 32 && (card.number.size() > 10 || w == 2);
                standing |= y >= 32;
            });
            if (!title || !total || !standing) throw std::runtime_error("Missing native score row or undersized total");
        }

        check_card(setup::live_rank_notice(3500, 2, "new pilot", false, true, 4, 0),
                   "3,500", "#3", "", Icon::Gain);
        mock_response = "TDS8\t0\n1\t1\t0\t1\t11111111111111111111111111111111\tPILOT\t5,000\tarcade\tToryu\n200";
        check_card(setup::live_rank_notice(3500, 4, "pilot", false, true, 4, 0),
                   "3,500", "STILL #1", "", Icon::Place);
        mock_response = "TDS8\t0\n200"; // Truly empty, not unreachable.
        check_card(setup::live_rank_notice(3500, 1, "pilot", false, false, 4, 0),
                   "3,500", "#1", "", Icon::Gain);
        // Old viewer cache exists above; failures cannot fabricate a rank.
        for (const char* response : {static_cast<const char*>(nullptr), "TDS7\t0\n200", "TDS5\t0\n200",
                                     "TDS8\t0\n1\t1\t1\t0\t-\tRival\t500\tarcade\tPending\n200",
                                     "TDS8\t0\n1\t1\t0\t2\t-\tRival\t500\tsaturn\tWrong edition\n200", "TDS8\t1\n200",
                                     "TDS8\t0\n2\t1\t0\t1\t11111111111111111111111111111111\tRival\t500\tarcade\tToryu\n200"}) {
            mock_response = response;
            check_card(setup::live_rank_notice(3500, 1, "pilot", false, true, 4, 0),
                       "3,500", "RANK N/A", "", Icon::Place);
        }
        auto check_subtitle = [](const score_notice::Notice& notice, std::string_view expected) {
            const auto message = score_notice::decode(score_notice::encode(notice));
            if (score_notice::present(message.icon, message.text).subtitle != expected)
                throw std::runtime_error("Lost edition or difficulty from toast");
        };
        check_subtitle(score_notice::with_run_details(estimate.project(3500, 1), true, true, 7), "Enhanced Edition · Difficulty 7");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, true, 4), "ST-V Arcade · Difficulty 4");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, false, 5), "Sega Saturn · Difficulty 5");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, false, 0), "Sega Saturn");
        check_subtitle(score_notice::result(3500), {});
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, true, 4, 0),
                       "ST-V Arcade · Difficulty 4 · Original scoring");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, false, 4, 7),
                       "Sega Saturn · Difficulty 4 · Fixed scoring");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), true, true, 4, 3),
                       "Enhanced Edition · Difficulty 4 · Partial fixes");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, false, 4, 3),
                       "Sega Saturn · Difficulty 4");
        check_subtitle(score_notice::with_run_details(score_notice::result(3500), false, true, 4, 8),
                       "ST-V Arcade · Difficulty 4");
        auto localized = score_notice::with_run_details(score_notice::result(3500), true, true, 4, 3);
        score_notice::localize_scoring_label(localized);
        check_subtitle(localized, "Enhanced Edition · Difficulty 4 · 一部修正");

        mock_response = "TDS8\t0\n200";
        curl_args.clear();
        for (auto level : {0, 9})
            check_card(setup::live_rank_notice(3500, 1, "pilot", false, true, level, 0),
                       "3,500", "RANK N/A", "", Icon::Place);
        if (!curl_args.empty()) throw std::runtime_error("Unknown difficulty queried a different board");
        auto queued = [&](Tape recording, const char* expected, const char* fixes) {
            recording.fields = 60;
            const auto path = dir / "queued-mode.tdr";
            terra_replay::write(path, recording);
            curl_args.clear();
            const auto notice = setup::queued_rank_notice(3500, 1, "pilot", path, 6);
            check_subtitle(notice, expected);
            check_card(notice, "3,500", "#1", "", Icon::Gain);
            if (!std::any_of(curl_args.begin(),curl_args.end(),[&](const auto& arg) {
                return arg.find(std::string("&scoring_fixes=") + fixes + "&difficulty=" +
                                std::to_string(recording.difficulty ? recording.difficulty : 6) + "&") != std::string::npos;
            })) throw std::runtime_error("Queued score queried the wrong verified board");
        };
        Tape past;
        past.arcade = true;
        queued(past,"ST-V Arcade · Difficulty 6 · Original scoring","off"); // minimal 14-byte v1
        past.enhanced = true; past.rules = BonusCap | SaturnMusic;
        queued(past,"Enhanced Edition · Difficulty 6 · Partial fixes","on"); // v2
        past.enhanced = false; past.rules = SaturnBullets;
        queued(past,"ST-V Arcade · Difficulty 6 · Original scoring","off"); // v3, visual extras only
        past = Tape{}; past.rules = saturn_fix_rules;
        queued(past,"Sega Saturn · Difficulty 6 · Fixed scoring","on"); // v4
        past.difficulty = 5;
        tape.rules = 0; // Current run/settings must not affect queued projection.
        queued(past,"Sega Saturn · Difficulty 5 · Fixed scoring","on"); // v5
        past.rules = 0; tape.rules = saturn_fix_rules;
        queued(past,"Sega Saturn · Difficulty 5 · Original scoring","off");
        past.arcade = true; past.enhanced = true; past.rules = saturn_fix_rules | SaturnMusic;
        queued(past,"Enhanced Edition · Difficulty 5 · Fixed scoring","on");
        curl_args.clear();
        const auto bad = setup::queued_rank_notice(3500, 1, "pilot", dir / "missing.tdr", 6);
        check_subtitle(bad, {});
        if (!curl_args.empty()) throw std::runtime_error("Unknown replay provenance reached a board");
        tape.rules = 0;

        observe_score(10, 0x0702, 0, 0, 0x0800);
        observe_score(11, 0x0a02, 0, 1, 0);
        observe_score(12, 0x0602, 567, 1, 0x0400);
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
