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
    else if (files[0])
        s.path = files[0];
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
        if (selection.open)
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
        SDL_ShowOpenFileDialog(picked, &selection, window, action == FileDialog::PlayStationDisc ? &ps_filter : &filter, 1, nullptr, false);
    else
        SDL_ShowOpenFolderDialog(picked, &selection, window, nullptr, false);
}

void Wizard::start_import(std::string path, std::optional<Game> edition) {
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
            arcade_files.select(source);
            if (!arcade_files.complete()) {
                feedback = arcade_files.game.empty() ? "BIOS selected. Choose sokyugrt.zip to validate and install both files."
                                                     : "Game ROM selected. Choose stvbios.zip to validate and install both files.";
                return;
            }
        }
    } catch (const fs::filesystem_error &) {
        error_message = "Cannot open that folder.";
        return;
    } catch (const std::exception &e) {
        error_message = e.what();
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

bool Wizard::save_setup_choice(const char *key, const char *value) {
    if (preferences.get("setup", key, "") == value) return true;
    try {
        preferences.set("setup", key, value);
        preferences.save();
        return true;
    } catch (const std::exception &e) {
        preferences = Preferences(files.home / "settings.ini");
        error_message = e.what();
        return false;
    }
}

void Wizard::begin_quick_install() {
    if (import_job.valid() || dialog_open()) return;
    show_page(Page::Files);
    if (!save_setup_choice("downloads", "active")) return;
    refresh_games();
    quick_install = true;
    install_step = 0;
    failed_downloads.clear();
    download_errors.clear();
    next_download();
}

bool Wizard::needs_download(Game game) const {
    const bool missing = game == Game::Arcade ? !has_arcade :
                         game == Game::Saturn ? !has_saturn : include_ps1 && !has_oubu;
    return missing && std::find(failed_downloads.begin(), failed_downloads.end(), game) == failed_downloads.end();
}

bool Wizard::more_downloads_queued() const {
    return quick_install && std::any_of(std::begin(install_order), std::end(install_order),
        [this](Game game) { return game != importing && needs_download(game); });
}

void Wizard::next_download() {
    for (Game game : install_order) {
        if (needs_download(game)) {
            ++install_step;
            importing = game;
            start_download();
            return;
        }
    }
    quick_install = false;
    if (!download_errors.empty()) {
        save_setup_choice("downloads", "paused");
        focus_content = true;
        error_message = download_errors;
        return;
    }
    show_page(Page::Ready);
    save_setup_choice("downloads", "complete");
}

void Wizard::pause_install() {
    quick_install = false;
    progress.cancel = true;

    save_setup_choice("downloads", "paused");
}

void Wizard::start_download() {
    if (import_job.valid() || dialog_open()) return;
    error_message.clear();
    feedback.clear();
    progress.cancel = false;
    progress.tracks = 0;
    progress.begin_bytes(0);
    download_status.attempt = 1;
    download_status.total = 0;
    download_status.bytes = 0;
    download_status.phase = game_download::Phase::Download;
    import_job = std::async(std::launch::async, [this, media = importing] {
        try {
            game_download::install(media, files.home, progress, download_status);
            return std::string{};
        } catch (const fs::filesystem_error &) {
            return std::string("Could not save game files. Check folder access and free space.");
        } catch (const std::exception &e) {
            return std::string(e.what());
        }
    });
}

void Wizard::poll_import() {
    poll_replay_transfer();
    std::string path;
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        path.swap(selection.path);
        if (!selection.error.empty()) {
            error_message = selection.error;
            selection.error.clear();
        }
    }
    if (!path.empty()) {
        if (file_dialog == FileDialog::ImportReplay) import_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ExportReplay) export_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ArcadeZip) start_import(path, Game::Arcade);
        else if (file_dialog == FileDialog::PlayStationDisc) start_import(path, Game::PlayStation);
        else start_import(path);
    }
    if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
        const auto failure = import_job.get();
        download_status.phase = game_download::Phase::Idle;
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
            error_message = failure;
        }
        if (quit_requested) return;
        focus_content = true;
        if (quick_install) {
            if (!error_message.empty()) {
                failed_downloads.push_back(importing);
                if (!download_errors.empty()) download_errors += "\n";
                const char *name = importing == Game::Arcade ? "ST-V Arcade" : importing == Game::Saturn ? "Saturn" : "Obu";
                download_errors += std::string(name) + " · " + error_message;
            }
            next_download();
        } else if (failure.empty() && error_message.empty() && !progress.cancel && dropped_paths.empty()) {
            if (importing == Game::PlayStation) {
                show_page(has_saturn || has_arcade ? Page::GameSettings : Page::Files);
                if (!has_saturn && !has_arcade) feedback = "Obu installed. Add an edition to play.";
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
