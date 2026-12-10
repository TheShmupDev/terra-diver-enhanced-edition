#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>

namespace terra_qa {

// Only included in the private timing build. Buffer output so disk I/O stays
// outside most measured intervals. host_audio_report flushes before _Exit.
class SubmitTrace {
public:
    void waited(uint64_t requested, uint64_t elapsed) {
        requested_wait += requested;
        actual_wait += elapsed;
    }

    void record(uint64_t field, uint64_t draw_started, uint64_t submitted, uint64_t returned,
                int empty, int dropped) {
        if (!initialized) {
            initialized = true;
            const char* path = SDL_getenv("TERRA_SUBMIT_TRACE");
            if (path && *path) {
                file = SDL_IOFromFile(path, "wb");
                if (!file) fail();
                if (!SDL_IOprintf(file, "field,submit_ns,return_ns,audio_empty,audio_dropped,"
                                        "draw_start_ns,requested_wait_total_ns,actual_wait_total_ns\n")) fail();
            }
        }
        if (!file) return;
        const int bytes = std::snprintf(buffer.data() + used, buffer.size() - used,
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%d,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
            field, submitted, returned, empty, dropped, draw_started, requested_wait, actual_wait);
        if (bytes < 0 || static_cast<size_t>(bytes) >= buffer.size() - used) fail();
        used += static_cast<size_t>(bytes);
        if (buffer.size() - used < 192) flush();
    }

    void close() {
        if (!file) return;
        flush();
        if (!SDL_CloseIO(file)) fail();
        file = nullptr;
    }

private:
    static void fail() {
        std::fprintf(stderr, "Could not write the QA submit trace: %s\n", SDL_GetError());
        std::abort();
    }
    void flush() {
        if (SDL_WriteIO(file, buffer.data(), used) != used) fail();
        used = 0;
    }
    uint64_t requested_wait = 0, actual_wait = 0;
    bool initialized = false;
    SDL_IOStream* file = nullptr;
    std::array<char, 65536> buffer{};
    size_t used = 0;
};

inline SubmitTrace submit_trace;
}
