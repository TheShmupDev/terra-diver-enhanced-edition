// macOS dummy audio fixture. Measure the actual SDL queue before playback,
// then optionally stall the producer while SDL's playback thread keeps going.
#include <SDL3/SDL.h>
#include <stdio.h>

static bool probe_resume(SDL_AudioStream* stream) {
    const int before = SDL_GetAudioStreamQueued(stream) / 4;
    const bool ok = SDL_ResumeAudioStreamDevice(stream);
    if (ok && before > 0) {
        if (SDL_getenv("TERRA_QA_STALL_AUDIO")) SDL_Delay(65);
        fprintf(stderr, "QA audio frames: %d -> %d\n", before, SDL_GetAudioStreamQueued(stream) / 4);
        fflush(stderr);
    }
    return ok;
}

__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hook = {
    probe_resume, SDL_ResumeAudioStreamDevice
};
