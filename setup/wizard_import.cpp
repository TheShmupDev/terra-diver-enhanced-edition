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
                               false);
    else
        SDL_ShowOpenFolderDialog(picked, &selection, window, nullptr, false);
}

void Wizard::start_import(std::string path, std::optional<Game> edition,
                          arcade::ZipKind kind) {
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
    } catch (const fs::filesystem_error &) {
        error_message = tr("Cannot open that folder.", "そのフォルダーを開けません。");
        return;
    } catch (const std::exception &e) {
        error_message = launcher_japanese ? std::string("取り込みを開始できません。ファイルを確認してください。\n") + e.what() : e.what();
        return;
    }
    cancel_saturn_badge_check();
    progress.cancel = false;
    progress.tracks = 0;
    progress.begin_bytes(0);
    import_job =
        std::async(std::launch::async, [this, source, game = importing, zips = arcade_files, kind]() mutable -> ImportResult {
            ImportResult result;
            try {
                if (game == Game::PlayStation)
                    ps_disc::import(source, files.home / "ps1-oubu", progress);
                else if (game == Game::Arcade) {
                    zips.select(source, kind);
                    result.selection = zips;
                    if (!zips.complete() || progress.cancel) return result;
                    arcade::import(zips, files.home / "stv", progress);
                } else
                    disc::import(source, files.home / "disc", progress);
                result.installed = true;
            } catch (const fs::filesystem_error &) {
                result.failure = "Cannot access files. Check folder access and free space.";
            } catch (const std::exception &e) {
                result.failure = e.what();
            }
            return result;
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
        if (file_dialog == FileDialog::ImportReplay) import_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ExportReplay) export_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ArcadeBiosZip) start_import(path, Game::Arcade, arcade::ZipKind::Bios);
        else if (file_dialog == FileDialog::ArcadeGameZip) start_import(path, Game::Arcade, arcade::ZipKind::Game);
        else if (file_dialog == FileDialog::SaturnFolder) start_import(path, Game::Saturn);
        else if (file_dialog == FileDialog::PlayStationDisc) start_import(path, Game::PlayStation);
        else start_import(path);
    }
    if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
        auto result = import_job.get();
        const auto &failure = result.failure;
        if (!progress.cancel && result.selection) arcade_files = std::move(*result.selection);
        refresh_games();
        files_badges_checked = 0;
        if (result.installed) {
            if (importing == Game::Arcade) {
                arcade_files = {};
                arcade_badge_stamp = arcade::installed_stamp(files.home / "stv");
                arcade_verified = arcade_badge_stamp.has_value();
            }
            if (importing == Game::Saturn) {
                saturn_badge_stamp = disc::installed_stamp(files.home / "disc");
                saturn_verified = saturn_badge_checked = saturn_badge_stamp.has_value();
            }
            if (importing != Game::PlayStation) {
                try {
                    write_settings_file(files.home / (importing == Game::Arcade ? "stv-setup-complete" : "setup-complete"), "1\n");
                } catch (const std::exception &e) {
                    error_message = e.what();
                }
            }
        } else if (!progress.cancel && !failure.empty()) {
            error_message = launcher_japanese ? "取り込めませんでした。ファイルと空き容量を確認してください。\n" + failure : failure;
        }
        if (quit_requested) return;
        focus_content = true;
        if (result.installed && !progress.cancel) {
            feedback = importing == Game::Arcade ? tr("Arcade is ready to play.", "アーケード版で遊べます。")
                     : importing == Game::Saturn ? tr("Sega Saturn is ready to play.", "セガサターン版で遊べます。")
                                                : tr("Ōbu is unlocked.", "追加機体 Ōbu を取り込みました。");
            // Stay on Files so players can see the result and explicitly choose to play.
        }
    }
    if (!import_job.valid() && !dropped_paths.empty()) {
        std::string next = std::move(dropped_paths.front());
        dropped_paths.pop_front();
        start_import(next);
    }
}

} // namespace setup
