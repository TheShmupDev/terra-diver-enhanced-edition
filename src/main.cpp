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
namespace p_soq {
// The translated ranking-screen loader also follows the selected loading speed.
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
        bool supplied_disc = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--accurate-drive" || arg == "--fast-drive") {
                p_soq::saturn_load_timing = arg == "--accurate-drive";
            } else {
                supplied_disc |= arg == "--cue";
                args.push_back(argv[i]);
            }
        }
        std::string drive_option = "--accurate-drive", cue_option = "--cue", cue;
        if (p_soq::saturn_load_timing) args.push_back(drive_option.data());
        if (!supplied_disc) {
            fs::path base = fs::absolute(argv[0]).parent_path();
#ifdef TERRA_HAS_SDL
            if (const char* executable_dir = SDL_GetBasePath()) base = fs::u8path(executable_dir);
#endif
            const fs::path disc = find_disc(base);
            if (disc.empty()) {
                std::fprintf(stderr, "Terra Diver needs the Japanese Rev A disc. Import it with port.py prepare or pass --cue followed by its path.\n");
                return 2;
            }
            cue = disc.string();
            args.push_back(cue_option.data());
            args.push_back(cue.data());
        }
        const int count = static_cast<int>(args.size());
        args.push_back(nullptr);
        return terra_saturn_main(count, args.data());
    } catch (const fs::filesystem_error& error) {
        std::fprintf(stderr, "Terra Diver: %s\n", error.what());
        return 2;
    }
}
