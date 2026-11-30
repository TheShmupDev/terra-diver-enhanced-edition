// Mix the original PlayStation sequencer's privately rendered cues at the SCSP clock.
#include "music.h"
#include "saturn.h"
#include "state.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>

bool stv_arranged_music = false;
namespace {
struct Track {
    std::ifstream stream;
    uint32_t length = 0, loop = 0;
};
constexpr uint32_t no_loop = std::numeric_limits<uint32_t>::max();
constexpr unsigned first = 0x5a;
// JUET 960821 game sound IDs. The stage-six bank uses song 1 for A,
// 2 for B and 3 for C. Their tempos and loop lengths match SLPS-01172.
constexpr const char* names[] = {"OPTITLE", "SELECT", "DEMO_B",
    "STG01", "BOSS01", "STG02", "BOSS02", "STG03", "BOSS03",
    "STG04", "BOSS04", "STG05", "BOSS05", "STG06", "BOSS06B", "BOSS06A",
    "OVER", "RANKING", "STAFF", "BOSS06C"};
std::array<Track, std::size(names)> tracks;
Track* playing = nullptr;
std::array<uint8_t, 4096 * 4> buffer;
uint32_t frame, buffer_at, buffer_frames, dirty, submitted;
bool paused;
int gain = 127, target = 127, ramp_samples;
int old_gain, ramp_length;

uint32_t little(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

void start(unsigned id) {
    playing = nullptr;
    if (id < first || id - first >= tracks.size()) return;
    auto& track = tracks[id - first];
    if (!track.length) return;
    playing = &track;
    frame = buffer_frames = 0;
    paused = false;
    gain = target = 127;
    ramp_samples = 0;
    sat_note("PlayStation music: %s", names[id - first]);
}
}

bool stv_music_open(const std::filesystem::path& folder) {
    playing = nullptr;
    tracks = {};
    dirty = submitted = 0;
    bool found = false;
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (!names[i]) continue;
        auto& track = tracks[i];
        track.stream.open(folder / (std::string(names[i]) + ".pcm"), std::ios::binary | std::ios::ate);
        if (!track.stream) continue;
        const auto size = track.stream.tellg();
        track.stream.seekg(0);
        uint8_t header[12];
        if (!track.stream.read(reinterpret_cast<char*>(header), sizeof header) ||
            std::memcmp(header, "TDM1", 4)) return false;
        track.length = little(header + 4);
        track.loop = little(header + 8);
        if (!track.length || size != std::streamoff(12 + uint64_t(track.length) * 4) ||
            (track.loop != no_loop && track.loop >= track.length)) return false;
        found = true;
    }
    return found;
}

void stv_music_write(uint32_t address, uint32_t value) {
    if (address >= 0x05a00700 && address < 0x05a00800 && !(address & 15))
        dirty |= 1u << ((address - 0x05a00700) / 16);
    if (address == 0x05a004e0 && (value & 128)) {
        submitted |= dirty;
        dirty = 0;
    }
}

void stv_music_commands(uint8_t* ram) {
    // By the next sound tick the SH-2 has published the game-level ID for
    // slot seven. Keep the cabinet sequence running for its status/finish IRQs.
    for (unsigned slot = 0; submitted; ++slot, submitted >>= 1) {
        if (!(submitted & 1)) continue;
        uint8_t* cmd = ram + 0x700 + slot * 16;
        if (cmd[0] == 6 || cmd[0] == 8) playing = nullptr;
        if (cmd[2] != 7) continue;
        if (cmd[0] == 1) start(cmd[3] == 2 ? ld8(0x060d0708 + 7 * 12) : 0);
        if (!playing) continue;
        switch (cmd[0]) {
        case 2: playing = nullptr; break;
        case 3: paused = true; break;
        case 4: paused = false; break;
        case 5:
            old_gain = gain;
            target = cmd[3];
            ramp_length = ramp_samples = int(cmd[4]) * 735;
            if (!ramp_samples) gain = target;
            cmd[3] = cmd[4] = 0;
            break;
        }
    }
}

void stv_music_mix(int16_t* stereo) {
    if (!playing || paused) return;
    if (frame == playing->length) {
        // Keep muting the original slot until another sequence starts.
        if (playing->loop == no_loop) return;
        frame = playing->loop;
        buffer_frames = 0;
    }
    if (!buffer_frames || frame - buffer_at >= buffer_frames) {
        buffer_at = frame;
        buffer_frames = std::min<uint32_t>(buffer.size() / 4, playing->length - frame);
        playing->stream.seekg(12 + std::streamoff(frame) * 4);
        if (!playing->stream.read(reinterpret_cast<char*>(buffer.data()), buffer_frames * 4)) {
            sat_note("PlayStation music read failed at sample %u", frame);
            playing = nullptr;
            return;
        }
    }
    if (ramp_samples) {
        --ramp_samples;
        gain = target + (old_gain - target) * ramp_samples / ramp_length;
    }
    const auto* data = buffer.data() + (frame++ - buffer_at) * 4;
    for (int channel = 0; channel < 2; ++channel, data += 2) {
        const auto sample = int16_t(uint16_t(data[0]) | uint16_t(data[1]) << 8);
        stereo[channel] = int16_t(std::clamp(int(stereo[channel]) + sample * gain / 127, -32768, 32767));
    }
}

void stv_music_state(State& state) {
    if (state.loading && state.pos == state.data.size()) {
        playing = nullptr;
        dirty = submitted = 0;
        return;
    }
    if (!state.loading && !stv_arranged_music) return;
    int32_t index = playing ? int32_t(playing - tracks.data()) : -1;
    state(index);
    state(frame);
    state(dirty);
    state(submitted);
    state(paused);
    state(gain);
    state(target);
    state(old_gain);
    state(ramp_length);
    state(ramp_samples);
    if (!state.loading) return;
    if (index < -1 || index >= int(tracks.size()) || ramp_samples < 0 ||
        ramp_samples > ramp_length || gain < 0 || gain > 255 || target < 0 || target > 255)
        state_fail("invalid ST-V music position or volume");
    playing = index < 0 || !stv_arranged_music ? nullptr : &tracks[size_t(index)];
    if (playing && frame > playing->length) state_fail("ST-V music cue differs from the saved game");
    buffer_frames = 0;
}
