#include "replay_launch.h"
#include "player_state.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#ifdef TERRA_HAS_SDL
#include <SDL3/SDL_filesystem.h>
#include "desktop/app_identity.h"
#include "stv/chooser.h"
#include "desktop/collection.h"
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
#endif

int terra_saturn_main(int argc, char** argv);
std::string sat_data_dir();
namespace fs = std::filesystem;
namespace p_soq {
// The translated screen graphics loaders follow the selected drive timing.
bool saturn_load_timing = true;
}

static fs::path find_disc(const fs::path& base) {
    // Portable builds keep the verified disc alongside the executable.
    fs::path portable = base / "disc" / "game.cue";
    if (fs::is_regular_file(portable)) return portable;
    // A source build keeps the user's original CUE at its imported location.
    std::ifstream imported(base / "disc-location.txt");
    std::string path;
    if (std::getline(imported, path) && fs::is_regular_file(fs::u8path(path)))
        return fs::u8path(path);
    return {};
}

int main(int argc, char** argv) {
    try {
        std::vector<char*> args{argv[0]};
        bool supplied_disc = false, supplied_save = false, prepared_oubu = false;
        fs::path base = fs::absolute(argv[0]).parent_path();
#ifdef TERRA_HAS_SDL
        terra_set_app_identity();
        if (const char* location = SDL_GetBasePath()) base = fs::u8path(location);
#endif
        std::string_view edition;
#ifdef TERRA_HAS_SDL
        if (argc == 3 && std::string_view(argv[1]) == "--media-library")
            return terra_media_library(fs::u8path(argv[2]));
#endif
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--edition") {
                if (++i >= argc) return 2;
                edition = argv[i];
                if (edition != "saturn" && edition != "saturn-oubu" && edition != "stv" &&
                    edition != "stv-oubu" && edition != "media") {
                    std::fprintf(stderr, "Unknown edition %s.\n", argv[i]);
                    return 2;
                }
            } else if (arg == "--oubu") {
                prepared_oubu = true; // Caller supplied the converted cue and ship tables.
            } else if (arg == "--accurate-drive" || arg == "--fast-drive") {
                p_soq::saturn_load_timing = arg == "--accurate-drive";
            } else {
                supplied_disc |= arg == "--cue";
                supplied_save |= arg == "--save";
                args.push_back(argv[i]);
            }
        }
#ifdef TERRA_HAS_SDL
        if (argc >= 2 && (std::string_view(argv[1]) == "--choose-edition" || std::string_view(argv[1]) == "--choose-installed" || std::string_view(argv[1]) == "--choose-sega")) return terra_edition::choose_source(argc, argv);
        const bool graphical_choice = argc == 1;
        while (graphical_choice) {
            if (const int status = terra_edition::choose(terra_edition::packaged(base), edition)) return status;
            if (edition.empty()) return 0;
            if (edition != "media") break;
            if (const int status = terra_media_library(base / "collection")) return status;
        }
        if (edition == "media") return terra_media_library(base / "collection");
        if (edition == "stv" || edition == "stv-oubu") {
            std::string ship_option = "--oubu";
            if (edition == "stv-oubu") args.push_back(ship_option.data());
            fs::path folder = fs::absolute(argv[0]).parent_path();
            if (const char* base = SDL_GetBasePath()) {
                fs::path resolved = fs::u8path(base);
#ifdef __APPLE__
                if (resolved.filename().empty()) resolved = resolved.parent_path();
                if (resolved.filename() == "Resources") resolved = resolved.parent_path() / "MacOS";
#endif
                folder = resolved.lexically_normal();
                if (folder.filename().empty()) folder = folder.parent_path();
            }
            return terra_edition::arcade(folder, args, graphical_choice);
        }
#endif
        std::string drive_option = "--accurate-drive", cue_option = "--cue", cue;
        if (p_soq::saturn_load_timing) args.push_back(drive_option.data());
        std::string cheat_option = "--cheat", tables, save_option = "--save", save;
        const bool yellow = edition == "saturn-oubu";
        if (yellow) {
            std::ifstream file(base / "saturn-oubu/tables.txt");
            if (!std::getline(file, tables)) {
                std::fprintf(stderr, "The Saturn Ōbu conversion is missing from this package.\n");
                return 2;
            }
            args.insert(args.end(), {cheat_option.data(), tables.data()});
            if (!supplied_save) {
                save = (fs::u8path(sat_data_dir()) / "TerraDiver/saturn-oubu.bup").string();
                args.insert(args.end(), {save_option.data(), save.data()});
            }
        }
        if (!supplied_disc) {
            const fs::path disc = yellow ? base / "saturn-oubu/game.cue" : find_disc(base);
            if (disc.empty()) {
                std::fprintf(stderr, "Terra Diver needs the Japanese Rev A disc. Import it with port.py prepare or pass --cue followed by its path.\n");
                return 2;
            }
            cue = disc.string();
            args.push_back(cue_option.data());
            args.push_back(cue.data());
        }
        player_state::oubu_variant = yellow || prepared_oubu;
        return terra_run_game(args, false, yellow || prepared_oubu, p_soq::saturn_load_timing);
    } catch (const fs::filesystem_error& error) {
        std::fprintf(stderr, "Terra Diver: %s\n", error.what());
        return 2;
    }
}
