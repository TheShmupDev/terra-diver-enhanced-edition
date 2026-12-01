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
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        if (selection.open)
            return;
        selection.open = true;
        file_dialog = action;
    }
    static const SDL_DialogFileFilter filter{"Arcade ZIP", "zip"};
    static const SDL_DialogFileFilter replay_filter{"Terra Diver replay", "tdr"};
    if (action == FileDialog::ImportReplay)
        SDL_ShowOpenFileDialog(picked, &selection, window, &replay_filter, 1, nullptr, false);
    else if (action == FileDialog::ExportReplay) {
        const auto name = selected_replay.filename().u8string();
        SDL_ShowSaveFileDialog(picked, &selection, window, &replay_filter, 1, name.c_str());
    } else if (select_file)
        SDL_ShowOpenFileDialog(picked, &selection, window, &filter, 1, nullptr, false);
    else
        SDL_ShowOpenFolderDialog(picked, &selection, window, nullptr, false);
}

void Wizard::start_import(std::string path) {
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
        if (name == "stvbios.zip" || name == "sokyugrt.zip")
            importing = Game::Arcade;
        else if (!editing_files) {
            if (fs::is_directory(source) && (fs::exists(source / "sokyugrt.zip") ||
                fs::exists(source / "stvbios.zip") || arcade::installed(source)))
                importing = Game::Arcade;
            else
                importing = Game::Saturn;
        }
        editing_files = true;
        if (importing == Game::Arcade) {
            arcade_files.select(source);
            if (!arcade_files.complete()) {
                feedback = arcade_files.game.empty() ? "BIOS ready. Choose sokyugrt.zip."
                                                     : "Game ready. Choose stvbios.zip.";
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
    import_job =
        std::async(std::launch::async, [this, source, game = importing, zips = arcade_files] {
            try {
                if (game == Game::Arcade)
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
    std::string path;
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        path.swap(selection.path);
        if (!selection.error.empty()) {
            error_message = selection.error;
            selection.error.clear();
            show_path = true;
        }
    }
    if (!path.empty()) {
        if (file_dialog == FileDialog::ImportReplay) import_replay(fs::u8path(path));
        else if (file_dialog == FileDialog::ExportReplay) export_replay(fs::u8path(path));
        else start_import(path);
    }
    if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
        error_message = import_job.get();
        if (error_message.empty()) {
            refresh_games();
            editing_files = false;
            show_path = false;
            path_input[0] = 0;
            arcade_files = {};
            if (dropped_paths.empty()) {
                show_page(Page::Ready);
                try {
                    write_settings_file(files.home / (importing == Game::Arcade ? "stv-setup-complete" : "setup-complete"), "1\n");
                } catch (const std::exception &e) {
                    error_message = e.what();
                }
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
