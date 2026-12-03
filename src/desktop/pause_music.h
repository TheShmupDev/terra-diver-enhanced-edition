#pragma once
#include "audio_mix.h"
#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

// A separate, short SDL queue keeps the guest's audio position and queued samples intact.
class PauseMusic {
    std::ifstream file;
    SDL_AudioStream* stream = nullptr;
    float current_gain = -1.f;
    // Verified split-track Rev A manifest, CD track 03. Skip its INDEX 00 pregap.
    static constexpr int start = 149 * 2352, bytes = 15349152;

    static std::filesystem::path track(const std::filesystem::path& medium) {
        namespace fs = std::filesystem;
        auto cue = medium;
#ifdef TERRA_STV
        const auto root = medium.parent_path().parent_path();
        std::error_code ec;
        auto installed = root / "disc" / "track03.bin";
        if (fs::is_regular_file(installed, ec)) return installed;
        // Source builds retain the original split CUE instead of renaming its tracks.
        std::ifstream location(root.parent_path() / "disc-location.txt");
        std::string path;
        if (!std::getline(location, path)) return {};
        cue = fs::u8path(path);
#endif
        std::ifstream tracks(cue);
        std::string line, name;
        while (std::getline(tracks, line)) {
            std::istringstream fields(line);
            std::string key, mode;
            fields >> key;
            if (key == "FILE") fields >> std::quoted(name, '"', '\0');
            int n;
            if (key == "TRACK" && fields >> n >> mode && n == 3 && mode == "AUDIO")
                return cue.parent_path() / fs::u8path(name);
        }
        return {};
    }

public:
    bool open(const std::string& medium) {
        file.open(track(std::filesystem::u8path(medium)), std::ios::binary | std::ios::ate);
        return file && file.tellg() == bytes && file.seekg(start);
    }
    void stop() {
        if (stream) SDL_DestroyAudioStream(stream);
        stream = nullptr;
        current_gain = -1.f;
    }
    ~PauseMusic() { stop(); }
    void pump(bool enabled, float gain) {
        if (!enabled) { stop(); return; }
        if (!file) return;
        if (!stream) {
            const SDL_AudioSpec spec{SDL_AUDIO_S16LE, 2, 44100};
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (!stream) { file.close(); file.setstate(std::ios::failbit); return; }
            SDL_SetAudioStreamGain(stream, gain);
            current_gain = gain;
            SDL_ResumeAudioStreamDevice(stream);
        } else if (gain != current_gain) {
            SDL_SetAudioStreamGain(stream, gain);
            current_gain = gain;
        }
        // Keep around 100 ms ahead. File and SDL I/O stay on the paused host thread.
        std::array<char, 4 * 2352> block;
        while (SDL_GetAudioStreamQueued(stream) < 17640) {
            file.read(block.data(), block.size());
            const int read = int(file.gcount());
            if (read && !SDL_PutAudioStreamData(stream, block.data(), read)) { stop(); file.setstate(std::ios::failbit); break; }
            if (file.eof()) { file.clear(); file.seekg(start); }
            if (!file || !read) break;
        }
    }
};
