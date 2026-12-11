#pragma once

#include "../session_action.h"
#include "game_focus.h"
#include "../replay.h"
#include "../oubu_assets.h"
#include "../stv/media_probe.h"
#include <iomanip>
#include <random>
#include <sstream>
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
inline fs::path replay_session;
inline constexpr std::string_view replay_session_arg = "--private-replay-session";
inline fs::path replay_session_base() {
    auto* path = SDL_GetPrefPath("Terra Diver", "Replay session");
    if (!path) return {};
    auto base = fs::u8path(path).lexically_normal();
    SDL_free(path);
    return base.has_filename() ? base : base.parent_path();
}
inline bool is_replay_session(const fs::path& path) {
    const auto base = replay_session_base();
    const auto name = path.filename().string();
    std::error_code ec;
    return !base.empty() && path.lexically_normal().parent_path() == base &&
           name.rfind("watch-", 0) == 0 && name.size() >= 9 && name.size() <= 28 &&
           name.find_first_not_of("0123456789-", 6) == name.npos &&
           fs::is_directory(fs::symlink_status(path, ec)) && !ec;
}
inline void take_replay_session(int& argc, char** argv) {
    if (argc < 3 || std::string_view(argv[1]) != replay_session_arg) return;
    const auto received = fs::u8path(argv[2]);
    if (is_replay_session(received)) replay_session = received;
    std::move(argv + 3, argv + argc + 1, argv + 1);
    argc -= 2;
}
inline void read_child_flag(int& argc, char** argv) {
    if (argc < 2) return;
#ifndef _WIN32
    take_replay_session(argc, argv);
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
    if (flag != "--game-session" && flag != "--enhanced-return-session" && flag != "--single-edition-session") return;
    child = supervised_child = true;
    other_enhanced = flag == "--enhanced-return-session";
    other_installed = flag == "--game-session" || other_enhanced;
    std::move(argv + 2, argv + argc + 1, argv + 1);
    --argc;
    take_replay_session(argc, argv);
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
    for (const auto* key : {"--settings", "--ship-library", "--scale", "--ranked-replays"}) {
        const auto value = option(current, key);
        if (!value.empty()) result.insert(result.end(), {key, value});
    }
    if (!arcade) result.push_back("--unified-arcade");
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
    for (auto key : {"--practise", "--record-replay", "--record-input", "--state-in", "--resume", "--resume-label"}) {
        auto it = std::find(command.begin() + 1, command.end(), key);
        if (it != command.end() && it + 1 != command.end()) command.erase(it, it + 2);
    }
}

inline bool has_flag(const Command& command, std::string_view flag) {
    return std::find(command.begin(), command.end(), flag) != command.end();
}

inline void change_game(Action request, bool arcade) {
    fresh_boot(current);
    if (request == Action::SwitchEdition || (request == Action::SwitchArcadeVariant && !arcade))
        current.swap(other);
    if (request != Action::SwitchArcadeVariant || current.empty()) return;
    const bool enhanced = !has_flag(current, "--enhanced");
    for (auto flag : {"--enhanced", "--oubu"})
        current.erase(std::remove(current.begin() + 1, current.end(), flag), current.end());
    if (enhanced) current.push_back("--enhanced");
    auto save = std::find(current.begin() + 1, current.end(), "--save");
    if (save != current.end() && ++save != current.end() && *save != "-")
        *save = utf8(fs::u8path(*save).parent_path() / (enhanced ? "enhanced.eep" : "stv.eep"));
    auto playback = std::find(current.begin() + 1, current.end(), "--play-replay");
    if (playback != current.end() && playback + 1 != current.end()) current.erase(playback, playback + 2);
}

inline bool current_arcade;
inline fs::path make_replay_session() {
    // Private profile directory, one randomly named slot per existing supervisor.
    try {
        const auto base = replay_session_base();
        if (base.empty()) return {};
        std::random_device entropy;
        for (int attempt = 0; attempt < 4; ++attempt) {
            auto dir = base / ("watch-" + std::to_string(entropy()) + "-" + std::to_string(entropy()));
            if (fs::create_directory(dir)) return dir;
        }
    } catch (const std::exception&) {}
    return {};
}

inline void cleanup_replay_session() {
    if (replay_session.empty()) return;
    std::error_code error;
    for (auto name : {"pending.tdr", "watch.tdr", "playing.tdr"})
        fs::remove(replay_session / name, error);
    fs::remove(replay_session, error);
}

inline fs::path active_medium(const Command& command, bool arcade) {
    const auto supplied = option(command, arcade ? "--cartridge" : "--cue");
    if (!supplied.empty()) return fs::u8path(supplied);
    const char* base = SDL_GetBasePath();
    if (!base) return {};
    const auto folder = fs::u8path(base);
    const auto relative = arcade ? "stv/cartridge.bin" :
        option(command, "--edition") == "saturn-oubu" ? "saturn-oubu/game.cue" : "disc/game.cue";
    const auto bundled = folder / relative;
    if (fs::is_regular_file(bundled)) return bundled;
    std::ifstream imported(folder / (arcade ? "stv-location.txt" : "disc-location.txt"));
    std::string path;
    return std::getline(imported, path) && !path.empty() ? fs::u8path(path) : fs::path{};
}

inline bool media_ready(const fs::path& media, bool arcade) {
    if (!fs::is_regular_file(media) || fs::file_size(media) == 0) return false;
    if (arcade) {
        auto check = [](const fs::path& path, size_t size, uint32_t crc) {
            std::vector<uint8_t> buffer(size);
            return roster::asset(path, size, crc, buffer.data());
        };
        return check(media, 0x1200000, 0x2b73a5da) &&
               check(media.parent_path() / "firmware.bin", 0x80000, 0xd71bebaa);
    }
    if (fs::file_size(media) > 256 * 1024) return false;
    std::ifstream cue(media);
    size_t tracks = 0;
    for (std::string line; std::getline(cue, line);) {
        std::istringstream words(line);
        std::string tag, name;
        if (!(words >> tag) || tag != "FILE") continue;
        if (!(words >> std::quoted(name, '"', '\0')) || name.empty()) return false;
        const auto track = media.parent_path() / fs::u8path(name);
        if (!fs::is_regular_file(track) || !fs::file_size(track)) return false;
        ++tracks;
    }
    return tracks != 0;
}

inline Command watch_command(const Command& original, bool arcade, const fs::path& staged,
                             const terra_replay::Tape& tape) {
    using namespace terra_replay;
    if (original.empty() || tape.arcade != arcade || tape.assisted_input)
        throw std::runtime_error("This replay needs a different edition or is not a verified player recording.");
    const auto variant = option(original, "--edition");
    const bool legacy = has_flag(original, "--oubu") || variant == "saturn-oubu";
    if (legacy != tape.oubu) throw std::runtime_error("This replay needs the matching legacy Ōbu setup.");
    auto medium_key = arcade ? "--cartridge" : "--cue";
    const auto media = active_medium(original, arcade);
    if (media.empty() || !media_ready(media, arcade))
        throw std::runtime_error("The replay’s original game files are missing. Import them in the launcher.");
    const auto track_arg = option(original, "--saturn-data");
    if (arcade && (tape.rules & SaturnBullets)) {
        std::vector<uint8_t> pack;
        const auto track = track_arg.empty() ? terra_stv_media::imported_track(media) : fs::u8path(track_arg);
        if (!terra_stv_media::read_rev_a_bullets(track, pack))
            throw std::runtime_error("This replay needs the imported Saturn Rev A bullet artwork.");
    }
    if ((tape.four_ships && !legacy) || (arcade && legacy)) {
        const auto library = option(original, "--ship-library");
        std::vector<uint8_t> ship(128030), selection(roster::name_palette + 32);
        std::array<uint8_t, 160> web{};
        const auto dir = library.empty() && legacy ? media.parent_path() : fs::u8path(library);
        if (dir.empty() || !roster::asset(dir / "oubu.bin", ship.size(), 0x734b324c, ship.data()) ||
            !roster::asset(dir / "oubu-web.bin", web.size(), 0x6fb40c0c, web.data()) ||
            (!legacy && !roster::asset(dir / "oubu-select.bin", selection.size(), 0x430ff2fb, selection.data())))
            throw std::runtime_error("This replay needs the optional Ōbu ship files.");
    }
    Command next{original.front(), medium_key, utf8(media), "--play-replay", utf8(staged)};
    if (arcade) {
        if (tape.enhanced) next.push_back("--enhanced");
        if (!track_arg.empty() && (tape.rules & SaturnBullets))
            next.insert(next.end(), {"--saturn-data", track_arg});
    } else next.push_back("--accurate-drive");
    for (const auto* key : {"--settings","--scale","--ship-library"}) {
        const auto value = option(original, key);
        if (!value.empty()) next.insert(next.end(), {key, value});
    }
    if (has_flag(original, "--fullscreen")) next.push_back("--fullscreen");
    if (legacy) {
        next.push_back("--oubu");
        if (!arcade) {
            const auto tables = option(original, "--cheat");
            if (tables.empty() || !fs::is_regular_file(fs::u8path(tables)))
                throw std::runtime_error("The replay needs the installed legacy Saturn Ōbu conversion.");
            next.insert(next.end(), {"--cheat", tables});
        }
    }
    return next;
}

inline bool verify_identity(const terra_replay::Tape& tape, bool arcade, int difficulty,
                            bool slowdown, int scoring_mask) {
    return tape.arcade == arcade && !tape.assisted_input && slowdown != tape.no_slowdown &&
           (!tape.difficulty || !difficulty || tape.difficulty == difficulty) &&
           (scoring_mask < 0 || (tape.rules & terra_replay::saturn_fix_rules) == scoring_mask);
}

inline std::string stage_watch(std::string_view bytes, bool arcade, int difficulty, bool slowdown, int mask) {
    try {
        if (replay_session.empty()) {
#ifdef _WIN32
            return "Replay playback is unavailable in this session.";
#else
            replay_session = make_replay_session();
#endif
        }
        if (replay_session.empty() || bytes.size() > terra_replay::max_bytes)
            return "Could not prepare the replay.";
        // The supervisor already owns the slot and expects only this fixed file.
        auto staging = replay_session / "pending.tdr";
        auto ready = replay_session / "watch.tdr";
        std::error_code ec;
        // Never leave a previous request consumable if a new download fails.
        fs::remove(ready, ec);
        if (ec) throw std::runtime_error("Could not clear the previous replay request.");
        fs::remove(staging, ec);
        if (ec) throw std::runtime_error("Could not clear the temporary replay.");
        std::ofstream file(staging, std::ios::binary | std::ios::trunc);
        file.write(bytes.data(), std::streamsize(bytes.size()));
        file.close();
        if (!file) throw std::runtime_error("Could not prepare the replay.");
        const auto tape = terra_replay::read(staging);
        if (!verify_identity(tape, arcade, difficulty, slowdown, mask))
            throw std::runtime_error("The replay does not match the selected score.");
        watch_command(current, arcade, ready, tape);
        fs::rename(staging, ready);
        return {};
    } catch (const std::exception& error) {
        std::error_code ec;
        if (!replay_session.empty()) fs::remove(replay_session / "pending.tdr", ec);
        return error.what();
    }
}

inline bool consume_watch() {
    if (replay_session.empty()) return false;
    const auto staged = replay_session / "watch.tdr";
    try {
        // Promote to a separate filename once: repeated exit codes cannot reuse the request.
        const auto playing = replay_session / "playing.tdr";
        if (!fs::is_regular_file(fs::symlink_status(staged))) return false;
        const auto tape = terra_replay::read(staged);
        auto next = watch_command(current, current_arcade, playing, tape);
        std::error_code ec;
        fs::remove(playing, ec);
        fs::rename(staged, playing);
        current = std::move(next);
        return true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Replay: %s\n", error.what());
        return false;
    }
}

#ifndef _WIN32
inline int replace_game(Action request) {
    if (request == Action::WatchReplay) {
        if (!consume_watch()) return 2;
    } else change_game(request, current_arcade);
    if (current.empty()) return 2;
    Command launch = current;
    const auto slot = utf8(replay_session);
    if (!slot.empty()) launch.insert(launch.begin() + 1, {std::string(replay_session_arg), slot});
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
    current_arcade = arcade;
    current.assign(argv, argv + argc);
    if (child) {
        if (!replay_session.empty()) prepare_watch = stage_watch;
        return {};
    }
    if (std::find(current.begin(), current.end(), "--headless") != current.end()) return {};
    if (!chosen.empty()) current.insert(current.end(), {"--edition", std::string(chosen)});
    if (other.empty()) other = other_game(current, arcade, assets);
    other_installed = !other.empty();
    other_enhanced = has_flag(other, "--enhanced");
#ifndef _WIN32
    relaunch = replace_game;
    prepare_watch = stage_watch;
    finish_session = cleanup_replay_session;
    return {};
#else
    replay_session = make_replay_session();
    struct Cleanup { ~Cleanup() { cleanup_replay_session(); } } cleanup;
    const auto session_dir = utf8(replay_session);
    for (;;) {
        std::vector<const char*> args{current.front().c_str(), other.empty() ? "--single-edition-session" :
            has_flag(other, "--enhanced") ? "--enhanced-return-session" : "--game-session"};
        if (!session_dir.empty()) args.insert(args.end(), {"--private-replay-session", session_dir.c_str()});
        for (size_t i = 1; i < current.size(); ++i) args.push_back(current[i].c_str());
        args.push_back(nullptr);
        SDL_Process* game = SDL_CreateProcess(args.data(), false);
        if (!game) {
            std::fprintf(stderr, "Could not start Terra Diver: %s\n", SDL_GetError());
            return 2;
        }
        terra_focus::allow_child(game);
        int status = 2;
        const bool finished = SDL_WaitProcess(game, true, &status);
        SDL_DestroyProcess(game);
        if (!finished) return 2;
        const auto request = static_cast<Action>(status);
        if (request == Action::WatchReplay) {
            if (!consume_watch()) return 2;
            continue;
        }
        if (request != Action::Restart && request != Action::SwitchEdition && request != Action::SwitchArcadeVariant)
            return status;
        if (request == Action::SwitchEdition || (request == Action::SwitchArcadeVariant && !current_arcade)) {
            if (other.empty()) return 2;
        }
        change_game(request, current_arcade);
        if (request == Action::SwitchEdition) current_arcade = !current_arcade;
        if (request == Action::SwitchArcadeVariant) current_arcade = true;
    }
#endif
}
}
