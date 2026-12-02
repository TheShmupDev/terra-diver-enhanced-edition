#include "wizard.h"
#include "wizard_widgets.h"
#include "../src/replay.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace setup {
namespace {
// Reserve each run's own directory atomically, even across two open launchers.
fs::path new_replay(const fs::path& home, bool arcade, bool ship, bool enhanced) {
    auto library = home / "replays";
    fs::create_directories(library);
    const auto now = std::time(nullptr);
    std::ostringstream label;
    label << std::put_time(std::localtime(&now), "%Y-%m-%d %H.%M.%S")
          << (enhanced ? " Enhanced" : arcade ? " ST-V" : " Saturn") << (ship ? " Oubu" : "");
    for (unsigned n = 0;; ++n) {
        auto name = label.str();
        if (n) name += " (" + std::to_string(n + 1) + ")";
        const auto folder = library / name;
        if (fs::create_directory(folder)) return folder / (name + ".tdr");
    }
}
}

void Wizard::refresh_replays() {
    replay_library.clear();
    shared_link.clear();
    try {
        const auto library = files.home / "replays";
        if (fs::is_directory(library)) {
            for (const auto& item : fs::directory_iterator(library)) {
                if (item.path().filename() == "online" && item.is_directory()) {
                    for (const auto& run : fs::directory_iterator(item.path())) {
                        if (!run.is_directory()) continue;
                        for (const auto& file : fs::directory_iterator(run.path()))
                            if (file.path().extension() == ".tdr" && file.is_regular_file())
                                replay_library.push_back(file.path());
                    }
                    continue;
                }
                auto name = item.path().filename();
                const auto replay = item.path() / (name.u8string() + ".tdr");
                if (fs::is_regular_file(replay)) replay_library.push_back(replay);
            }
        }
        std::sort(replay_library.rbegin(), replay_library.rend());
        if (std::find(replay_library.begin(), replay_library.end(), selected_replay) == replay_library.end())
            selected_replay = replay_library.empty() ? fs::path{} : replay_library.front();
    } catch (const fs::filesystem_error&) {
        error_message = "Could not read the replay library.";
    }
}

void Wizard::record_game(Game game, bool enhanced) {
    try {
        auto path = new_replay(files.home, game == Game::Arcade, false, enhanced);
        launch(game, false, path, true, enhanced);
        if (!game_process) fs::remove(path.parent_path());
    } catch (const std::exception& e) {
        error_message = e.what();
    }
}

void Wizard::watch_replay() {
    try {
        const auto tape = terra_replay::read(selected_replay);
        if (tape.arcade ? !has_arcade : !has_saturn) {
            show_page(Page::Files);
            feedback = tape.arcade ? "Install ST-V Arcade for this replay." : "Install Saturn for this replay.";
            return;
        }
        if ((tape.four_ships || tape.oubu) && !has_oubu) {
            show_page(Page::Experimental);
            feedback = "Install Obu to watch this replay.";
            return;
        }
        if ((tape.rules & terra_replay::SaturnBullets) && !has_saturn) {
            show_page(Page::Files);
            feedback = "Install the Saturn disc to watch this Enhanced replay with Saturn bullet graphics.";
            return;
        }
        launch(tape.arcade ? Game::Arcade : Game::Saturn, tape.oubu, selected_replay, false, tape.enhanced);
    } catch (const std::exception& e) {
        error_message = e.what();
    }
}

void Wizard::import_replay(const fs::path& path) {
    feedback.clear();
    error_message.clear();
    try {
        auto tape = terra_replay::read(path);
        auto copy = new_replay(files.home, tape.arcade, tape.oubu, tape.enhanced);
        try {
            terra_replay::write(copy, tape);
        } catch (...) {
            std::error_code ignored;
            fs::remove(copy.parent_path(), ignored);
            throw;
        }
        selected_replay = copy;
        shared_link.clear();
        refresh_replays();
        feedback = "Imported " + path.filename().u8string() + ".";
    } catch (const std::exception& e) {
        error_message = e.what();
    }
}

void Wizard::export_replay(const fs::path& path) {
    feedback.clear();
    error_message.clear();
    try {
        terra_replay::write(path, terra_replay::read(selected_replay));
        feedback = "Exported to " + path.u8string();
    } catch (const std::exception& e) {
        error_message = e.what();
    }
}

void Wizard::poll_replay_transfer() {
    using namespace std::chrono_literals;
    if (!replay_transfer.valid() || replay_transfer.wait_for(0ms) != std::future_status::ready) return;
    auto result = replay_transfer.get();
    error_message = result.error;
    feedback.clear();
    if (!result.saved.empty()) {
        selected_replay = result.saved;
        refresh_replays();
        feedback = "Saved to your replay library.";
        watch_replay();
    } else if (!result.download.empty()) {
        import_replay(result.download);
        std::error_code ignored;
        fs::remove_all(result.download.parent_path(), ignored);
    } else if (!result.link.empty()) {
        shared_link = result.link;
        feedback = SDL_SetClipboardText(shared_link.c_str()) ? "Link copied. Downloads open after playback verification." : "Replay shared.";
    }
}

void Wizard::replays_page() {
    ImGui::BeginDisabled(dialog_open() || replay_transfer.valid());
    if (button("Online leaderboard", true)) show_page(Page::OnlineReplays);
    if (has_arcade || has_saturn)
        body_text("Record from a fresh game with separate scores. Quit the game to finish recording.", muted);
    if (has_arcade && button("Record Enhanced Edition", true)) record_game(Game::Arcade, true);
    if (has_saturn && button("Record Saturn", true)) record_game(Game::Saturn);
    if (has_arcade && has_saturn) ImGui::SameLine();
    if (has_arcade && button("Record ST-V Arcade", true)) record_game(Game::Arcade);
    ImGui::Spacing();
    body_text("Replay library");
    if (button("Import replay...")) browse(true, FileDialog::ImportReplay);
    ImGui::SameLine();
    if (button("Import copied link")) {
        char* text = SDL_GetClipboardText();
        replay_transfer = std::async(std::launch::async, fetch_online, trim(text ? text : ""), files.home);
        SDL_free(text);
        shared_link.clear();
        error_message.clear();
        feedback = "Importing replay…";
    }
    if (selected_replay.empty()) {
        body_text("You can also drop a .tdr replay here.", muted);
    } else {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##recording", selected_replay.stem().u8string().c_str())) {
            for (const auto& path : replay_library) {
                ImGui::PushID(path.u8string().c_str());
                if (ImGui::Selectable(path.stem().u8string().c_str(), selected_replay == path)) {
                    selected_replay = path;
                    shared_link.clear();
                    feedback.clear();
                    error_message.clear();
                }
                if (selected_replay == path) ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (button("Play replay", true)) watch_replay();
        ImGui::SameLine();
        if (button("Export replay...")) browse(true, FileDialog::ExportReplay);
        if (selected_replay.parent_path().parent_path() != files.home / "replays/online" &&
            preferences.online_enabled("replay_uploads")) share_replay_controls();
    }
    ImGui::EndDisabled();
    if (!shared_link.empty()) {
        body_text(shared_link);
        if (button("Copy link again")) SDL_SetClipboardText(shared_link.c_str());
    }
    if (!feedback.empty()) body_text(feedback, mint);
}

void Wizard::share_replay_controls() {
    ImGui::Spacing();
    const bool scores_allowed = preferences.online_enabled("score_uploads");
    if (scores_allowed) ImGui::Checkbox("Include my score on the leaderboard", &submit_score);
    const bool ranked = scores_allowed && submit_score;
    bool name_ok = true;
    if (ranked) {
        if (suggested_pilot.empty()) {
            static constexpr const char* first[] = {"Admiral", "Captain", "Cosmic", "Turbo", "Wobbly", "Major", "Sneaky", "Orbital"};
            static constexpr const char* last[] = {"Waffle", "Turnip", "Crouton", "Noodle", "Pickle", "Muffin", "Teapot", "Pudding"};
            suggested_pilot = std::string(first[SDL_rand(8)]) + " " + last[SDL_rand(8)];
            const auto saved = preferences.get("replays", "pilot", suggested_pilot);
            SDL_strlcpy(pilot_name, saved.c_str(), sizeof pilot_name);
        }
        ImGui::TextUnformatted("Pilot name");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##pilot", pilot_name, sizeof pilot_name);
        const bool edited = ImGui::IsItemDeactivatedAfterEdit();
        auto name = trim(pilot_name);
        if (name.empty()) name = suggested_pilot;
        name_ok = name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") == name.npos;
        if (!name_ok) body_text("Use letters, numbers, spaces, dots, underscores or hyphens.", muted);
        if (!ImGui::IsItemActive() && name_ok) {
            SDL_strlcpy(pilot_name, name.c_str(), sizeof pilot_name);
            if (edited || preferences.get("replays", "pilot", "") != name) {
                try {
                    preferences.set("replays", "pilot", name);
                    preferences.save();
                } catch (const std::exception& e) { error_message = e.what(); }
            }
        }
    }
    ImGui::BeginDisabled(!name_ok);
    if (button("Share & copy link", true)) {
        replay_transfer = std::async(std::launch::async, share_online, selected_replay,
                                     ranked ? std::string(pilot_name) : std::string(), files.home / "settings.ini");
        shared_link.clear();
        error_message.clear();
        feedback = "Sharing replay…";
    }
    ImGui::EndDisabled();
}
} // namespace setup
