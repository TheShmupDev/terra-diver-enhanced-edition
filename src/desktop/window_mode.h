#pragma once

namespace terra_window {
enum Mode { Windowed, Borderless, Fullscreen };
inline constexpr const char* names[] = {"Windowed", "Borderless", "Full screen"};

inline Mode from_settings(bool fullscreen, bool exclusive) {
    if (!fullscreen) return Windowed;
    return exclusive ? Fullscreen : Borderless;
}

Mode current();
void select(Mode mode);
}
