#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#ifdef TERRA_HAS_SDL
#include <SDL3/SDL_filesystem.h>
#endif

int terra_saturn_main(int argc, char** argv);
namespace fs = std::filesystem;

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
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]) == "--cue") return terra_saturn_main(argc, argv);
    try {
        fs::path base = fs::absolute(argv[0]).parent_path();
#ifdef TERRA_HAS_SDL
        if (const char* executable_dir = SDL_GetBasePath()) base = fs::u8path(executable_dir);
#endif
        fs::path disc = find_disc(base);
        if (disc.empty()) {
            std::fprintf(stderr, "Terra Diver needs the Japanese Rev A disc. Import it with port.py prepare or pass --cue followed by its path.\n");
            return 2;
        }
        std::string option = "--cue", cue = disc.string();
        std::vector<char*> args(argv, argv + argc);
        args.push_back(option.data());
        args.push_back(cue.data());
        args.push_back(nullptr);
        return terra_saturn_main(argc + 2, args.data());
    } catch (const fs::filesystem_error& error) {
        std::fprintf(stderr, "Terra Diver: %s\n", error.what());
        return 2;
    }
}
