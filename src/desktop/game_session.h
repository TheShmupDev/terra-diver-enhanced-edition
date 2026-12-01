#pragma once

#include "../session_action.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace terra_session {
using Command = std::vector<std::string>;
namespace fs = std::filesystem;

inline Command current, other;
inline bool child = false;
inline void read_child_flag(int& argc, char** argv) {
    if (argc < 2) return;
#ifndef _WIN32
    // A process replacing itself carries the exact return command, including
    // custom media, settings, save paths and the original ship variant.
    auto end = argv + argc;
    auto tail = std::find(argv + 1, end, std::string_view("--return-game"));
    if (tail != end) {
        other.assign(tail + 1, end);
        argc = int(tail - argv);
        *tail = nullptr;
    }
#else
    const std::string_view flag(argv[1]);
    if (flag != "--game-session" && flag != "--single-edition-session") return;
    child = true;
    other_installed = flag == "--game-session";
    std::move(argv + 2, argv + argc + 1, argv + 1);
    --argc;
#endif
}

inline std::string option(const Command& args, std::string_view name) {
    auto it = std::find(args.begin() + 1, args.end(), name);
    return it != args.end() && ++it != args.end() ? *it : std::string{};
}

inline std::string utf8(const fs::path& path) {
    const auto s = path.u8string();
    return {s.begin(), s.end()};
}

inline fs::path program_directory(fs::path assets) {
    assets = assets.lexically_normal();
    if (assets.filename().empty()) assets = assets.parent_path();
#ifdef __APPLE__
    if (assets.filename() == "Resources") return assets.parent_path() / "MacOS";
#endif
    return assets;
}

inline Command other_game(const Command& current, bool arcade, const fs::path& assets) {
    const auto exe = fs::absolute(fs::u8path(current.front()));
    const auto folder = assets.empty() ? exe.parent_path() : program_directory(assets);
    std::error_code ec;
    const auto installed = [&](const fs::path& path) { return fs::is_regular_file(path, ec); };
    const auto name = (arcade ? "TerraDiver" : "TerraDiverSTV") + exe.extension().string();
    auto program = folder / name;
    // Source builds keep the two engines in separate build directories.
    if (!installed(program)) {
        for (const auto* dir : {arcade ? "host" : "stv", arcade ? "apple-silicon" : "stv-release"}) {
            program = folder.parent_path() / dir / name;
            if (installed(program)) break;
        }
    }
    if (!installed(program)) return {};
    const auto medium = fs::u8path(option(current, arcade ? "--cartridge" : "--cue"));
    const auto relative = arcade ? "disc/game.cue" : "stv/cartridge.bin";
    fs::path media;
    for (const auto& root : {medium.parent_path().parent_path(), assets, program.parent_path()}) {
        if (installed(root / relative)) { media = root / relative; break; }
    }
    if (media.empty()) {
        std::ifstream imported(program.parent_path() / (arcade ? "disc-location.txt" : "stv-location.txt"));
        std::string path;
        if (std::getline(imported, path) && installed(fs::u8path(path))) media = fs::u8path(path);
    }
    if (media.empty()) return {};
    Command result{utf8(program), arcade ? "--cue" : "--cartridge", utf8(media)};
    for (const auto* key : {"--settings", "--ship-library", "--scale"}) {
        const auto value = option(current, key);
        if (!value.empty()) result.insert(result.end(), {key, value});
    }
    if (std::find(current.begin(), current.end(), "--fullscreen") != current.end()) result.push_back("--fullscreen");
    const auto save = option(current, "--save");
    if (!save.empty()) {
        const auto target = fs::u8path(save).parent_path() / (arcade ? "backup.bin" : "stv.eep");
        result.insert(result.end(), {"--save", save == "-" ? "-" : utf8(target)});
    }
    return result;
}

inline void fresh_boot(Command& command) {
    // Protect the completed recording and start at power-on on the next boot.
    for (auto key : {"--record-replay", "--record-input", "--state-in", "--resume", "--resume-label"}) {
        auto it = std::find(command.begin() + 1, command.end(), key);
        if (it != command.end() && it + 1 != command.end()) command.erase(it, it + 2);
    }
}

#ifndef _WIN32
inline int replace_game(Action request) {
    fresh_boot(current);
    if (request == Action::SwitchEdition) current.swap(other);
    if (current.empty()) return 2;
    Command launch = current;
    launch.push_back("--return-game");
    launch.insert(launch.end(), other.begin(), other.end());
    std::vector<char*> argv;
    for (auto& arg : launch) argv.push_back(arg.data());
    argv.push_back(nullptr);
    // The cold boot inherits the launcher log and any explicit debugger
    // connection. Release the previous engine's open media and devices.
    const int debugger = std::atoi(option(current, "--agent").c_str());
    const int limit = getdtablesize();
    for (int fd = 3; fd < limit; ++fd)
        if (fd != debugger) fcntl(fd, F_SETFD, FD_CLOEXEC);
    execvp(argv.front(), argv.data());
    std::perror("Could not restart Terra Diver");
    return 2;
}
#endif

// Keep the launcher attached to one session across multiple cold boots. Each
// engine receives fresh machine globals, and only one game runs at a time.
inline std::optional<int> supervise(int argc, char** argv, bool arcade, const fs::path& assets,
                                    std::string_view chosen = {}) {
    if (child) return {};
    current.assign(argv, argv + argc);
    if (std::find(current.begin(), current.end(), "--headless") != current.end()) return {};
    if (!chosen.empty()) current.insert(current.end(), {"--edition", std::string(chosen)});
    if (other.empty()) other = other_game(current, arcade, assets);
    other_installed = !other.empty();
#ifndef _WIN32
    relaunch = replace_game;
    return {};
#else
    for (;;) {
        std::vector<const char*> args{current.front().c_str(), other.empty() ? "--single-edition-session" : "--game-session"};
        for (size_t i = 1; i < current.size(); ++i) args.push_back(current[i].c_str());
        args.push_back(nullptr);
        SDL_Process* game = SDL_CreateProcess(args.data(), false);
        if (!game) {
            std::fprintf(stderr, "Could not start Terra Diver: %s\n", SDL_GetError());
            return 2;
        }
        int status = 2;
        const bool finished = SDL_WaitProcess(game, true, &status);
        SDL_DestroyProcess(game);
        if (!finished) return 2;
        if (status != int(Action::Restart) && status != int(Action::SwitchEdition)) return status;
        fresh_boot(current);
        if (status == int(Action::SwitchEdition)) {
            if (other.empty()) return 2;
            current.swap(other);
        }
    }
#endif
}
}
