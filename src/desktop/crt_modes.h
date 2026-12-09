#pragma once
#include <iterator>
#include <string_view>

namespace terra_crt {
enum Choice { Off, Lottes, Royale, LottesLite };
// Keep the shipped key/index for regular Lottes; it is not the Lite shader.
inline constexpr const char* const keys[] = {"off", "lottes-fast", "royale", "lottes-lite"};
inline constexpr const char* const names[] = {"Off", "Lottes", "Royale", "Lottes Lite"};
inline constexpr int count = std::size(keys);
static_assert(std::size(names) == count);
constexpr Choice from_setting(std::string_view key) {
    for (int i = 0; i < count; ++i)
        if (key == keys[i]) return Choice(i);
    return Off;
}
}
