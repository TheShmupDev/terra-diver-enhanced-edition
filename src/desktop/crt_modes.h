#pragma once
#include <iterator>
#include <string_view>

namespace terra_crt {
enum Choice { Off, Lottes, Royale, LottesLite, Pvm };
// Keep the shipped key/index for regular Lottes; it is not the Lite shader.
inline constexpr const char* const keys[] = {"off", "lottes-fast", "royale", "lottes-lite", "pvm"};
inline constexpr const char* const names[] = {"Off", "Lottes", "Royale", "Lottes Lite", "PVM"};
inline constexpr int count = std::size(keys);
static_assert(std::size(names) == count);
// User-facing order is separate from the renderer IDs and saved keys above.
inline constexpr Choice menu_order[] = {Off, LottesLite, Lottes, Pvm, Royale};
inline constexpr const char* const menu_names[] = {
    names[menu_order[0]], names[menu_order[1]], names[menu_order[2]], names[menu_order[3]], names[menu_order[4]]
};
static_assert(std::size(menu_order) == count);
constexpr int menu_index(Choice choice) {
    for (int i = 0; i < count; ++i)
        if (menu_order[i] == choice) return i;
    return 0;
}
static_assert(menu_index(Off) == 0 && menu_index(LottesLite) == 1 &&
              menu_index(Lottes) == 2 && menu_index(Pvm) == 3 && menu_index(Royale) == 4);

constexpr Choice from_setting(std::string_view key) {
    for (int i = 0; i < count; ++i)
        if (key == keys[i]) return Choice(i);
    return Off;
}
}
