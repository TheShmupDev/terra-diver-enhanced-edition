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
        s.error = "Drop the folder here or paste its path.";
    else if (files[0])
        s.path = files[0];
    s.open = false;
}

bool Wizard::dialog_open() {
    std::lock_guard<std::mutex> l(selection.mutex);
    return selection.open;
}

void Wizard::browse(bool select_file) {
    {
        std::lock_guard<std::mutex> l(selection.mutex);
        if (selection.open)
            return;
        selection.open = true;
    }
    static const SDL_DialogFileFilter arcade_filter{"Arcade ZIP", "zip"}, ps_filter{"PlayStation disc", "chd;cue;bin;img"};
    const auto &filter = importing == Game::PlayStation ? ps_filter : arcade_filter;
    if (select_file)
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
                importing = disc::looks_like_playstation(source) ? Game::PlayStation : Game::Saturn;
        }
        editing_files = true;
        if (importing == Game::PlayStation && !ps_supported)
            throw std::runtime_error("This installer needs the PlayStation runtime. Install the current playtest.");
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
                else if (game == Game::PlayStation)
                    disc::import(source, files.home / "playstation/disc", progress, disc::Version::PlayStation);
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
    if (!path.empty())
        start_import(path);
    if (import_job.valid() && import_job.wait_for(0ms) == std::future_status::ready) {
        error_message = import_job.get();
        if (error_message.empty()) {
            refresh_games();
            if (importing == Game::PlayStation) ps_enabled = has_ps;
            editing_files = false;
            show_path = false;
            path_input[0] = 0;
            show_page(Page::Disc);
        }
    }
    if (!import_job.valid() && !dropped_paths.empty()) {
        std::string next = std::move(dropped_paths.front());
        dropped_paths.pop_front();
        start_import(next);
    }
}

} // namespace setup
