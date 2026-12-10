// QA timestamps for the last desktop pad sample and the following SDL presentation.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

static Uint64 sampled;

#ifdef __APPLE__
static const bool *timed_keyboard(int *count) {
    const bool *keys = SDL_GetKeyboardState(count);
#else
const bool *SDL_GetKeyboardState(int *count) {
    static const bool *(*keyboard)(int *);
    if (!keyboard) keyboard = dlsym(RTLD_NEXT, "SDL_GetKeyboardState");
    const bool *keys = keyboard(count);
#endif
    sampled = SDL_GetTicksNS();
    return keys;
}

#ifdef __APPLE__
static bool timed_present(SDL_Renderer *renderer) {
    Uint64 submitted = SDL_GetTicksNS();
    bool shown = SDL_RenderPresent(renderer);
#else
bool SDL_RenderPresent(SDL_Renderer *renderer) {
    static bool (*present)(SDL_Renderer *);
    if (!present) present = dlsym(RTLD_NEXT, "SDL_RenderPresent");
    Uint64 submitted = SDL_GetTicksNS();
    bool shown = present(renderer);
#endif
    Uint64 now = SDL_GetTicksNS();
    static FILE *trace;
    if (!trace) {
        trace = fopen(getenv("TERRA_FRAME_TRACE"), "w");
        if (!trace) abort();
        // The game exits with _Exit after the final field.
        setvbuf(trace, NULL, _IOLBF, 0);
    }
    if (shown) fprintf(trace, "%llu %llu %llu\n", (unsigned long long)now,
                       (unsigned long long)sampled, (unsigned long long)submitted);
    sampled = 0;
    return shown;
}

// Only these exact 50 ms silent chunks distinguished the old host's
// artificial prefill/recovery from the original game's own PCM.
static void trace_audio_push(const void *buf, int len) {
    if (len != 2205 * 4) return;
    const char *path = getenv("TERRA_AUDIO_TRACE");
    if (!path) return;
    const unsigned char *bytes = buf;
    for (int i = 0; i < len; ++i)
        if (bytes[i]) return;
    FILE *log = fopen(path, "a");
    if (log) {
        fputs("silent-prefill\n", log);
        fclose(log);
    }
}

#ifdef __APPLE__
static bool timed_audio(SDL_AudioStream *stream, const void *buf, int len) {
    trace_audio_push(buf, len);
    return SDL_PutAudioStreamData(stream, buf, len);
}
#else
bool SDL_PutAudioStreamData(SDL_AudioStream *stream, const void *buf, int len) {
    static bool (*put)(SDL_AudioStream *, const void *, int);
    if (!put) put = dlsym(RTLD_NEXT, "SDL_PutAudioStreamData");
    trace_audio_push(buf, len);
    return put(stream, buf, len);
}
#endif

#ifdef __APPLE__
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void *probe, *original; } hooks[] = {
    {timed_keyboard, SDL_GetKeyboardState}, {timed_present, SDL_RenderPresent},
    {timed_audio, SDL_PutAudioStreamData}
};
#endif
