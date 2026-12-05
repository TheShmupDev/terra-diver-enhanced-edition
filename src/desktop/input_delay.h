#pragma once

#include <string_view>

namespace terra_input_delay {
inline constexpr char key[] = "reduce_input_delay";
inline constexpr char label[] = "Reduce input delay";

// Keep an explicit old opt-out when two independent switches become one.
inline constexpr bool from_settings(std::string_view shared, std::string_view saturn, std::string_view arcade) {
    if (shared == "true") return true;
    if (shared == "false") return false;
    return saturn != "false" && arcade != "false";
}
} // namespace terra_input_delay
