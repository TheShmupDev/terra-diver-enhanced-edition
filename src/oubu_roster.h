// The selection screen can offer a fourth logical pilot. The Sega player
// object retains its three-entry art/AI index, separately for each controller.
#pragma once
#include "game_language.h"
#include "saturn/sh2.h"
#include "stv/enhanced.h"
#include <array>
#include <cstdint>

namespace roster {
inline bool available{}, enabled{}, arcade{}, legacy{};
inline std::array<uint8_t, 2> fourth{};
inline bool any() { return fourth[0] || fourth[1]; }
inline bool pilot(unsigned player) { return player < 2 && fourth[player]; }
inline uint32_t cursors() { return arcade ? 0x060bd9f6 : 0x060c5576; }
inline uint32_t scene() { return arcade ? 0x0608da80 : 0x0608ffb8; }
inline bool selecting() { return ld8(scene()) == (arcade ? 10u : 11u); }
inline bool dual() { return !(ld16(cursors() - (arcade ? 84 : 80)) & 0x40); }
inline const char* setting() { return enhanced::active ? "enhanced_oubu" : arcade ? "arcade_oubu" : "saturn_oubu"; }

inline unsigned move(unsigned player, bool forward, bool exclude_other) {
    const unsigned old = pilot(player) ? 4 : ld8(cursors() + player);
    const unsigned other = pilot(player ^ 1) ? 4 : ld8(cursors() + (player ^ 1));
    const int step = forward ? 1 : -1;
    auto next = [&](int n) { return (n - 1 + step + 4) % 4 + 1; };
    unsigned choice = next(old);
    if (exclude_other && choice == other) choice = next(choice);
    fourth[player] = choice == 4;
    return choice == 4 ? 2 : choice;
}

inline void set(bool on) {
    enabled = available && on && !legacy;
    if (!enabled && selecting()) fourth = {};
}
}
