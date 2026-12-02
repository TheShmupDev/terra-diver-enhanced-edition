#pragma once
#include <cstdint>
#include <string>
#include "practise.h"

namespace player_state {
inline constexpr int slot_count = 100;
enum class Action { None, Save, Load, Practise, Retry, Finish };
inline Action pending{};
inline bool practising{}, serializing{}, restoring{}, resume_scene{}, resume_combat{};
inline bool oubu_variant{};
inline void (*capture)(){};

// These two continuations enter the translated game with the SH-2 stack
// already restored. No host return addresses are persisted.
bool request(Action action, int slot = 1);
bool available();
uint32_t resume_game();
bool protect_scores();
bool can_capture();
bool slots_available();
std::string slot_description(int slot, bool previous = false);
bool load_previous(int slot);
void host_restored();
}
