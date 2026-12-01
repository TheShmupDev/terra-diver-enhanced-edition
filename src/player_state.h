#pragma once
#include <cstdint>

namespace player_state {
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
bool occupied(int slot);
void host_restored();
}
