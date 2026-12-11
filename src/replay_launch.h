#pragma once
#include "replay.h"
#include "practise_setup.h"
#include "saturn_timing.h"
#include "oubu_assets.h"
#include "oubu_library.h"
#ifdef TERRA_HAS_SDL
#include <SDL3/SDL_filesystem.h>
#endif
#include <cstdio>
#include <string_view>

int terra_saturn_main(int argc, char** argv);

inline int terra_run_game(std::vector<char*>& args, bool arcade, bool oubu, bool accurate = true) {
    using namespace terra_replay;
    uint64_t limit = max_fields;
    std::vector<std::string> options;
    try {
        roster::arcade = arcade;
        roster::legacy = oubu;
        for (size_t i = 1; i < args.size(); ++i) {
            if (std::string_view(args[i]) != "--ship-library") continue;
            if (i + 1 == args.size()) throw std::runtime_error("Missing imported PS1 ship folder.");
            roster::library = fs::absolute(fs::u8path(args[i + 1]));
            args.erase(args.begin() + i, args.begin() + i + 2);
            break;
        }
        if (!oubu && roster::library.empty()) {
#ifdef TERRA_HAS_SDL
            if (auto *profile = SDL_GetPrefPath("Terra Diver", "Playtest")) {
                roster::library = fs::u8path(profile) / "ps1-oubu";
                SDL_free(profile);
            }
#endif
        }
        if (!oubu && !roster::library.empty()) roster::load(roster::library);
        for (size_t i = 1; i < args.size(); ++i) {
            const std::string_view flag(args[i]);
            if (flag == "--practise") {
                if (practise::launch_requested || i + 1 == args.size() ||
                    !practise::decode(args[i + 1], practise::options))
                    throw std::runtime_error("Invalid practise setup.");
                practise::launch_requested = true;
                args.erase(args.begin() + i, args.begin() + i + 2);
                --i;
                continue;
            }
            if (flag != "--record-replay" && flag != "--play-replay" && flag != "--ranked-replays") continue;
            if (mode != Mode::Off || i + 1 == args.size())
                throw std::runtime_error("Choose one replay action and file.");
            mode = flag == "--play-replay" ? Mode::Play : Mode::Record;
            destination = fs::u8path(args[i + 1]);
            if (flag == "--ranked-replays") score_queue = destination;
            args.erase(args.begin() + i, args.begin() + i + 2);
            --i;
        }
        if (mode != Mode::Off) {
            if (practise::launch_requested)
                throw std::runtime_error("Practise requires an unranked session without a replay.");
#ifndef TERRA_HAS_SDL
            throw std::runtime_error("Replays require a desktop build with SDL.");
#endif
            if (enhanced::active && (!arcade || oubu)) throw std::runtime_error("Choose Enhanced Edition with the standard arcade cartridge.");
            if (!accurate) throw std::runtime_error("Replays require the original drive timing.");
            // Only presentation, diagnostic output and trusted local media may vary.
            // Other machine/debug options could change a run without being in its tape.
            for (size_t i = 1; i < args.size(); ++i) {
                const std::string_view arg(args[i]);
                if (mode == Mode::Record && (arg == "--headless" || arg == "--input" || arg == "--virtual-input"))
                    tape.assisted_input = true;
                if (arg == "--headless" || arg == "--fullscreen" || arg == "--accurate-drive") continue;
                if (arg == "--settings" || arg == "--save" || arg == "--cue" || arg == "--cartridge" ||
                    arg == "--out" || arg == "--peek" || arg == "--shot" || arg == "--scale" ||
                    (mode == Mode::Play && (arg == "--log" || arg == "--progress" || arg == "--progress-keep" ||
                                            arg == "--watch" || arg == "--watch-vblanks")) ||
                    (arg == "--cheat" && !arcade && oubu) ||
                    (mode == Mode::Record && (arg == "--input" || arg == "--vblanks" || arg == "--virtual-input"))) {
                    if (++i < args.size()) {
                        if (mode == Mode::Record && arg == "--save") local_save = fs::u8path(args[i]);
                        if (arg == "--vblanks") {
                            const auto requested = std::stoull(args[i]);
                            if (requested && requested < limit) limit = requested;
                        }
                        continue;
                    }
                }
                throw std::runtime_error("Unsupported replay option: " + std::string(arg));
            }
            if (mode == Mode::Play) {
                tape = read(destination);
                if (tape.four_ships && !roster::available) throw std::runtime_error("Import your PS1 disc on the Files tab to watch this Ōbu replay.");
                // Enhanced can play stock arcade inputs using the rules stored in the tape.
                if (tape.arcade != arcade || tape.oubu != oubu || (tape.enhanced && !enhanced::active && !enhanced::unified_arcade))
                    throw std::runtime_error("This replay needs the matching edition and Oubu ship setting.");
                if (enhanced::unified_arcade) enhanced::active = tape.enhanced;
            } else {
                tape.arcade = arcade;
                tape.oubu = oubu;
                tape.enhanced = enhanced::active;
            }
            options = {"--save", "-", "--clock", "1997-01-28T12:00:00"};
            if (score_queue.empty()) {
                options.push_back("--vblanks");
                options.push_back(std::to_string(mode == Mode::Play ? tape.fields : limit));
            }
            for (auto& arg : options) args.push_back(arg.data());
        }
        terra_timing::saturn_clock = mode == Mode::Play ? tape.saturn_clock : terra_timing::SaturnClock::Disc;
        const int count = int(args.size());
        args.push_back(nullptr);
        return terra_saturn_main(count, args.data());
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s: %s\n", mode == Mode::Off ? "Terra Diver" : "Replay", error.what());
        return 2;
    }
}
