#pragma once
#include <cstdint>
#include <filesystem>

extern bool stv_arranged_music;
bool stv_music_open(const std::filesystem::path& folder);
void stv_music_write(uint32_t address, uint32_t value);
void stv_music_commands(uint8_t* ram);
void stv_music_mix(int16_t* stereo);
struct State;
void stv_music_state(State& state);
