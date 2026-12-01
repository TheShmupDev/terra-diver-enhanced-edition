#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// The PS runtime keeps its controller configuration beside its executable.
// Give it a writable copy; the disc and the application bundle stay read-only.
inline int terra_play_special(const std::filesystem::path& game, const std::vector<char*>& args,
                              const std::filesystem::path& package) {
    namespace fs = std::filesystem;
    std::string id;
    std::ifstream identity(package / "runtime-id.txt");
    if (!std::getline(identity, id) || id.size() != 64 ||
        id.find_first_not_of("0123456789abcdef") != std::string::npos) {
        std::fprintf(stderr, "This package needs the PlayStation runtime and disc.\n");
        return 2;
    }
    char* pref = SDL_GetPrefPath("TerraDiver", "PlayStation");
    if (!pref) return 2;
    const auto profile = fs::u8path(pref);
    SDL_free(pref);
    const auto runtime = profile / id;
    if (!fs::is_directory(runtime)) {
        // Race a second launch only at the rename of a complete runtime.
        std::string prefix = "runtime-" + std::to_string(SDL_GetTicksNS());
        auto staging = profile / prefix;
        while (!fs::create_directory(staging)) staging += "-";
        try {
            const auto payload = staging / "runtime";
            fs::copy(package / "runtime", payload, fs::copy_options::recursive);
            std::error_code error;
            fs::rename(payload, runtime, error);
            if (error && !fs::is_directory(runtime)) throw fs::filesystem_error("PlayStation runtime", runtime, error);
            fs::remove_all(staging);
        } catch (...) {
            fs::remove_all(staging);
            throw;
        }
    }
#ifdef _WIN32
    const auto binary = runtime / "TerraDiverSpecial.exe";
#else
    const auto binary = runtime / "TerraDiverSpecial";
#endif
    auto utf8 = [](const fs::path& path) {
        auto str = path.u8string();
        return std::string(str.begin(), str.end());
    };
    const auto save = profile / "cards";
    fs::create_directories(save);
    std::vector<std::string> values{utf8(binary), "--no-launcher", "--game", utf8(game / "game.toml"),
        "--disc", utf8(game / "disc/game.cue"), "--memcard-dir", utf8(save)};
    for (size_t i = 1; i < args.size(); ++i) values.emplace_back(args[i]);
    std::vector<const char*> command;
    for (const auto& arg : values) command.push_back(arg.c_str());
    command.push_back(nullptr);
    const auto props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, command.data());
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, utf8(profile).c_str());
    auto* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) { std::fprintf(stderr, "%s\n", SDL_GetError()); return 2; }
    int status = 2;
    SDL_WaitProcess(process, true, &status);
    SDL_DestroyProcess(process);
    return status;
}
