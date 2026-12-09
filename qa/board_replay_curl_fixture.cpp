#include <SDL3/SDL.h>
#include <string_view>
namespace setup {
SDL_Process* start_curl(const char* const* args, bool capture) {
    const char* last = nullptr;
    for (auto p = args; *p; ++p) last = *p;
    if (!last) return nullptr;
    const char* replacement[] = { SDL_getenv("TERRA_QA_WATCH"), last, nullptr };
    return replacement[0] ? SDL_CreateProcess(replacement, capture) : nullptr;
}
int curl_exit_code(SDL_Process*, int status) { return status; }
}
