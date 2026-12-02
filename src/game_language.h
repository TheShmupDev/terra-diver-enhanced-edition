// The original Sega games select one of two scripts. Full English also draws
// translations for artwork and menus that Raizing left in Japanese.
#pragma once
#include <string_view>

namespace terra_language {
enum Mode { Japanese, Raizing, Full, Count };
inline constexpr const char* names[Count] = {"Japanese", "Raizing English", "Full English"};
inline constexpr const char* keys[Count] = {"japanese", "raizing", "english"};

inline Mode from_setting(std::string_view value) {
    for (int i = 0; i < Count; ++i)
        if (value == keys[i]) return static_cast<Mode>(i);
    return Japanese;
}

inline Mode active = Japanese;
inline bool uses_export_script() { return active != Japanese; }
}
