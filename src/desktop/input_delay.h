#pragma once

#include <string_view>

namespace terra_input_delay {
inline constexpr char key[] = "reduce_input_delay";
inline constexpr char label[] = "Reduce input delay";
inline constexpr char preview_key[] = "preview_sprites";
inline constexpr char help[] =
    "Shows the latest completed sprite frame and previews supported player movement and shots. "
    "Turn off to keep the original sprite timing and presentation.";

inline constexpr bool combined_on(bool early, bool preview) { return early && preview; }

// Keep an explicit old opt-out when two independent switches become one.
inline constexpr bool from_settings(std::string_view shared, std::string_view saturn, std::string_view arcade) {
    if (shared == "true") return true;
    if (shared == "false") return false;
    return saturn != "false" && arcade != "false";
}
} // namespace terra_input_delay
