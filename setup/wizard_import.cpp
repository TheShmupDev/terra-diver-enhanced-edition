#include "wizard.h"
#include <algorithm>
#include <cctype>
#include <chrono>

namespace setup {
using namespace std::chrono_literals;

static void SDLCALL picked(void *context, const char *const *files, int) {
    auto &s = *static_cast<Selection *>(context);
    std::lock_guard<std::mutex> lock(s.mutex);
    if (!files)
        s.error = "Could not open the file chooser. " + std::string(SDL_GetError());
    else
        for (; *files; ++files) s.paths.emplace_back(*files);
    s.open = false;
}

bool Wizard::dialog_open() {
    std::lock_guard<std::mutex> l(selection.mutex);
    return selection.open;
}

void Wizard::browse(bool select_file, FileDialog action) {
    if (pad_mode) {
        file_dialog = action;
        choosing_path = true;
        focus_content = true;
        if (!browse_folder.empty()) list_folder(browse_folder);
        else {
            const char* start = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
            if (!start) start = SDL_GetUserFolder(SDL_FOLDER_HOME);
            list_folder(start ? fs::u8path(start) : files.home);
        }
        return;
    }
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        if (selection.open || !selection.paths.empty())
            return;
        selection.open = true;
        file_dialog = action;
    }
    static const SDL_DialogFileFilter filter{"Arcade ZIP", "zip"};
    static const SDL_DialogFileFilter ps_filter{"PlayStation disc (ISO, CUE or BIN)", "iso;cue;bin"};
    static const SDL_DialogFileFilter replay_filter{"Replay (.tdr)", "tdr"};
    if (action == FileDialog::ImportReplay)
        SDL_ShowOpenFileDialog(picked, &selection, window, &replay_filter, 1, nullptr, false);
    else if (action == FileDialog::ExportReplay) {
        const auto name = selected_replay.filename().u8string();
        SDL_ShowSaveFileDialog(picked, &selection, window, &replay_filter, 1, name.c_str());
    } else if (select_file)
        SDL_ShowOpenFileDialog(picked, &selection, window, action == FileDialog::PlayStationDisc ? &ps_filter : &filter, 1, nullptr,
                               action == FileDialog::ArcadeZip);
    else
        SDL_ShowOpenFolderDialog(picked, &selection, window, nullptr, false);
}

void Wizard::start_import(std::string path, std::optional<Game> edition,
                          const std::vector<std::string>& companions) {
    if (import_job.valid() || path.empty())
        return;
    if (path.size() > 1 && path.front() == '"' && path.back() == '"')
        path = path.substr(1, path.size() - 2);
    error_message.clear();
    feedback.clear();
    const auto source = fs::u8path(path);
    try {
        auto name = source.filename().u8string();
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        if (edition) {
            importing = *edition;
        } else if (ps_disc::recognizes(source)) {
            importing = Game::PlayStation;
        } else {
            const bool folder = fs::is_directory(source);
            const bool arcade = name == "stvbios.zip" || name == "sokyugrt.zip" ||
                (folder && (arcade::installed(source) ||
                            std::any_of(fs::directory_iterator(source), fs::directory_iterator{}, [](const auto& item) {
                                if (!item.is_regular_file()) return false;
                                auto name = item.path().filename().u8string();
                                std::transform(name.begin(), name.end(), name.begin(),
                                               [](unsigned char c) { return char(std::tolower(c)); });
                                return name == "sokyugrt.zip" || name == "stvbios.zip";
                            })));
            importing = arcade ? Game::Arcade : Game::Saturn;
        }
        if (page != Page::Files) show_page(Page::Files);
        if (importing == Game::Arcade) {
            // Validate all explicitly selected ZIP inputs before committing
            // the selection or starting the one shared import job.
            auto selected = arcade_files;
            selected.select(source);
            for (const auto& other : companions) selected.select(fs::u8path(other));
            arcade_files = std::move(selected);
            if (!arcade_files.complete()) {
                feedback = arcade_files.game.empty() ? tr("BIOS selected. Choose sokyugrt.zip to validate and install both files.", "BIOSを選択しました。sokyugrt.zip も選んでください。")
                                                     : tr("Game ROM selected. Choose stvbios.zip to validate and install both files.", "ゲームROMを選択しました。stvbios.zip も選んでください。");
                return;
            }
        }
    } catch (const fs::filesystem_error &) {
        error_message = tr("Cannot open that folder.", "そのフォルダーを開けません。");
        return;
    } catch (const std::exception &e) {
        error_message = launcher_japanese ? std::string("取り込みを開始できません。ファイルを確認してください。\n") + e.what() : e.what();
        return;
    }
    progress.cancel = false;
    progress.tracks = 0;
    progress.begin_bytes(0);
    import_job =
        std::async(std::launch::async, [this, source, game = importing, zips = arcade_files] {
            try {
                if (game == Game::PlayStation)
                    ps_disc::import(source, files.home / "ps1-oubu", progress);
                else if (game == Game::Arcade)
                    arcade::import(zips, files.home / "stv", progress);
                else
                    disc::import(source, files.home / "disc", progress);
                return std::string{};
            } catch (const fs::filesystem_error &) {
                return std::string("Cannot copy files. Check folder access and free space.");
            } catch (const std::exception &e) {
                return std::string(e.what());
            }
        });
}

void Wizard::poll_import() {
    poll_replay_transfer();
    std::vector<std::string> paths;
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        paths.swap(selection.paths);
        if (!selection.error.empty()) {
            error_message = selection.error;
            selection.error.clear();
        }
    }
    if (!paths.empty()) {
        auto path = std::move(paths.front());
        paths.erase(paths.begin());
        if (file_dialog == FileDialog::ImportReplay) import_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ExportReplay) export_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ArcadeZip) start_import(path, Game::Arcade, paths);
        else if (file_dialog == FileDialog::ArcadeFolder) start_import(path, Game::Arcade);
        else if (file_dialog == FileDialog::SaturnFolder) start_import(path, Game::Saturn);
        else if (file_dialog == FileDialog::PlayStationDisc) start_import(path, Game::PlayStation);
        else start_import(path);
    }
    if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
        const auto failure = import_job.get();
        refresh_games();
        if (failure.empty()) {
            files_path[0] = 0;
            arcade_files = {};
            if (importing != Game::PlayStation) {
                try {
                    write_settings_file(files.home / (importing == Game::Arcade ? "stv-setup-complete" : "setup-complete"), "1\n");
                } catch (const std::exception &e) {
                    error_message = e.what();
                }
            }
        } else if (!progress.cancel) {
            error_message = launcher_japanese ? "取り込めませんでした。ファイルと空き容量を確認してください。\n" + failure : failure;
        }
        if (quit_requested) return;
        focus_content = true;
        if (failure.empty() && error_message.empty() && !progress.cancel && dropped_paths.empty()) {
            if (importing == Game::PlayStation) {
                show_page(has_saturn || has_arcade ? Page::GameSettings : Page::Files);
                if (!has_saturn && !has_arcade) feedback = tr("Obu installed. Add an edition to play.", "Ōbuを取り込みました。プレイするにはゲームデータも取り込んでください。");
            } else {
                show_page(Page::Ready);
            }
        }
    }
    if (!import_job.valid() && !dropped_paths.empty()) {
        std::string next = std::move(dropped_paths.front());
        dropped_paths.pop_front();
        start_import(next);
    }
}

} // namespace setup
