#pragma once

namespace terra_audio {
enum Channel { Music, Effects, Menu, Count };
struct VolumeControl {
    const char* key;
    const char* label;
    int initial;
};
inline constexpr VolumeControl master{"volume", "Master volume", 85};
inline constexpr VolumeControl controls[Count] = {
    {"music_volume", "Background music", 100},
    {"effects_volume", "Sound effects", 100},
    {"menu_volume", "Menu music", 75},
};

// Host preferences, independent of the emulated machine and its save states.
inline int music = 100, effects = 100;

inline int scale(int sample, int percent) {
    return percent == 100 ? sample : sample * percent / 100;
}

inline float menu_gain(int master, int menu) {
    // At 100% the pause track plays at its original 35% of master volume.
    return .35f * (master / 100.f) * (menu / 100.f);
}
}
