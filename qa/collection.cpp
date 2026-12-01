// Exercise the same SDL loaders, presentation clock and texture upload as the gallery.
#include "../src/desktop/collection.cpp"
#include <set>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    if (!SDL_Init(SDL_INIT_AUDIO | SDL_INIT_VIDEO)) return 2;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("Media QA", 320, 240, SDL_WINDOW_HIDDEN, &window, &renderer)) return 2;
    auto items = catalog(fs::u8path(argv[1]));
    auto sega = catalog(fs::u8path(argv[1]), false);
    const auto saturn = std::count_if(items.begin(), items.end(), [](const auto& item) {
        return item.shelf == "Saturn disc audio";
    });
    if (!terra_has_ps_media(fs::u8path(argv[1])) || sega.size() != size_t(saturn) ||
        std::any_of(sega.begin(), sega.end(), [](const auto& item) { return item.shelf != "Saturn disc audio"; }))
        return 1;
    std::printf("%zu Saturn recordings available with PlayStation skipped.\n", sega.size());
    std::set<fs::path> visited;
    int films = 0, stills = 0;
    for (const auto& item : items) {
        Player p;
        if (!visited.insert(item.stem).second || !p.start(item, renderer)) {
            std::fprintf(stderr, "%s open failed: %s\n", item.title.c_str(), SDL_GetError()); return 1;
        }
        if (item.still) {
            if (!p.texture || p.audio) return 1;
            ++stills;
            continue;
        }
        if (!p.toggle() || !p.paused ||
            !p.seek(p.duration() * .5) || std::abs(p.position() - p.duration() * .5) > .001 ||
            !p.picture(p.position()) || !p.seek(0) || !p.picture(0) || !p.toggle() || p.paused) {
            std::fprintf(stderr, "%s playback failed: %s\n", item.title.c_str(), SDL_GetError());
            return 1;
        }
        if (p.texture) {
            if (!p.picture(p.duration()) || p.last != p.frames - 1) return 1;
            ++films;
        }
        if (std::none_of(p.pcm.get(), p.pcm.get() + size_t(p.samples) * 4, [](Uint8 b) { return b != 0; })) {
            std::fprintf(stderr, "%s has silent audio.\n", item.title.c_str());
            return 1;
        }
    }
    std::printf("%zu entries opened with SDL; %d stills and %d complete movies.\n", items.size(), stills, films);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return films == 12 && stills == 5 && (items.size() == 119 || items.size() == 68) ? 0 : 1;
}
