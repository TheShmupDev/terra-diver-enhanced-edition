#include <SDL3/SDL_filesystem.h>
#include "../desktop/game_session.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include "chooser.h"
#include "../desktop/app_identity.h"
#include "../desktop/collection.h"
#include "board.h"
#include "enhanced.h"
#include "../player_state.h"
#include "../replay_launch.h"
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif

int terra_saturn_main(int argc, char** argv);

int main(int argc, char** argv) {
    terra_session::read_child_flag(argc, argv);
    terra_set_app_identity();
    if (argc == 3 && std::string_view(argv[1]) == "--media-library")
        return terra_media_library(std::filesystem::u8path(argv[2]));
    if (argc >= 2 && (std::string_view(argv[1]) == "--choose-edition" || std::string_view(argv[1]) == "--choose-installed" || std::string_view(argv[1]) == "--choose-sega")) return terra_edition::choose_source(argc, argv);
    const char* assets = SDL_GetBasePath();
    if (auto status = terra_session::supervise(argc, argv, true, assets ? std::filesystem::u8path(assets) : std::filesystem::path{})) return *status;
    std::vector<char*> args{argv[0]};
    std::string flag = "--cartridge", image;
    bool supplied = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--oubu") { stv_oubu = true; continue; }
        if (std::string_view(argv[i]) == "--unified-arcade") { enhanced::unified_arcade = true; continue; }
        if (std::string_view(argv[i]) == "--enhanced") { enhanced::active = true; continue; }
        if (std::string_view(argv[i]) == "--saturn-data") {
            if (++i >= argc) { std::fprintf(stderr, "Missing Saturn data track.\n"); return 2; }
            enhanced_data_track = std::filesystem::u8path(argv[i]);
            continue;
        }
        supplied |= std::string_view(argv[i]) == flag;
        args.push_back(argv[i]);
    }
    if (!supplied) {
        const char* base = SDL_GetBasePath();
        if (!base) return 2;
        const auto folder = std::filesystem::u8path(base);
        auto cart = folder / "stv" / "cartridge.bin";
        if (!std::filesystem::is_regular_file(cart)) {
            std::ifstream imported(folder / "stv-location.txt");
            std::string location;
            if (std::getline(imported, location)) cart = std::filesystem::u8path(location);
        }
        auto utf8 = cart.u8string();
        image.assign(utf8.begin(), utf8.end());
        args.push_back(flag.data());
        args.push_back(image.data());
    }
    player_state::oubu_variant = stv_oubu;
    return terra_run_game(args, true, stv_oubu);
}
