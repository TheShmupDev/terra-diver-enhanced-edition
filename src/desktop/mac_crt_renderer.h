#pragma once

#include "crt_modes.h"
#include <string>
#include <string_view>

namespace terra_mac_crt {
// Royale and PVM have been qualified on gameplay pixels at both 1080p and 4K.
// No hint for other presets, an explicit driver, forced CPU, or systems
// without compatibility GL. If GL fails at creation, keep SDL's fallback order.
template <class Driver>
std::string preference(terra_crt::Choice mode, const char* explicit_driver, const char* gpu,
                       int count, Driver driver) {
    if ((mode != terra_crt::Royale && mode != terra_crt::Pvm) || (explicit_driver && *explicit_driver) ||
        (gpu && std::string_view(gpu) == "0")) return {};
    std::string ordered = "opengl";
    bool available = false;
    for (int i = 0; i < count; ++i) {
        const char* name = driver(i);
        if (!name || !*name) continue;
        if (std::string_view(name) == "opengl") available = true;
        else { ordered += ','; ordered += name; }
    }
    return available ? ordered : std::string{};
}
} // namespace terra_mac_crt
