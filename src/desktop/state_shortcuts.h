#pragma once

namespace terra_shortcuts {
enum Shortcut { Save, Load, Previous, Next, Practise, Retry, Count };
struct Definition { const char* key; const char* label; const char* keyboard; };
inline constexpr Definition definitions[Count] = {
    {"save_state", "Save state", "F5"}, {"load_state", "Load state", "F8"},
    {"previous_slot", "Previous save slot", "F6"}, {"next_slot", "Next save slot", "F7"},
    {"practise", "Practise setup", "F2"}, {"retry_practise", "Retry practise section", "F3"}
};
}
