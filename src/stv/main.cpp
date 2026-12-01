#include <SDL3/SDL_filesystem.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include "chooser.h"
#include "../desktop/collection.h"
#include "board.h"
#include "music.h"
#include "special_rank.h"

int terra_saturn_main(int argc, char** argv);

int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "--media-library")
        return terra_media_library(std::filesystem::u8path(argv[2]));
    if (argc >= 2 && (std::string_view(argv[1]) == "--choose-edition" || std::string_view(argv[1]) == "--choose-installed")) return terra_edition::choose_source(argc, argv);
    std::vector<char*> args{argv[0]};
    std::string flag = "--cartridge", image;
    bool supplied = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--special-rank") { stv_rank::enabled = true; continue; }
        if (std::string_view(argv[i]) == "--arranged-music") { stv_arranged_music = true; continue; }
        if (std::string_view(argv[i]) == "--oubu") { stv_oubu = true; continue; }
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
    int count = static_cast<int>(args.size());
    args.push_back(nullptr);
    return terra_saturn_main(count, args.data());
}
