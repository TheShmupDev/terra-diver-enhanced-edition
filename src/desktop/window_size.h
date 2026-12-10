#pragma once

#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>

namespace terra_window_size {
inline constexpr const char* key = "window_size";
inline constexpr const char* legacy = "legacy";
inline constexpr int max_multiplier = 10, default_multiplier = 3;
struct Size {
    int w = 0, h = 0;
    constexpr bool operator==(Size other) const { return w == other.w && h == other.h; }
    constexpr bool operator!=(Size other) const { return !(*this == other); }
};
struct Choice {
    int multiplier = 0; // Zero means Custom. An absent custom geometry keeps the current window.
    Size custom{};
    constexpr bool operator==(Choice other) const { return multiplier == other.multiplier && custom == other.custom; }
    constexpr bool operator!=(Choice other) const { return !(*this == other); }
};
inline constexpr Size base_client{320, 240}; // SDL window units, not emulated pixels or framebuffer pixels.
inline constexpr bool valid(Size size) { return size.w > 0 && size.h > 0; }
inline constexpr bool fits(Size size, Size available) {
    return valid(size) && size.w <= available.w && size.h <= available.h;
}
inline constexpr Size client_for(Choice choice) {
    if (choice.multiplier >= 1 && choice.multiplier <= max_multiplier)
        return {base_client.w * choice.multiplier, base_client.h * choice.multiplier};
    return choice.custom;
}
inline int number(std::string_view text) {
    int value = 0;
    if (text.empty()) return 0;
    const auto* end = text.data() + text.size();
    const auto [at, error] = std::from_chars(text.data(), end, value);
    return at == end && error == std::errc{} && value > 0 ? value : 0;
}
inline Choice parse(std::string_view stored, int legacy_scale = default_multiplier) {
    if (stored == "custom") return {};
    if (stored.substr(0, 7) == "custom:") {
        const auto text = stored.substr(7);
        const auto divider = text.find('x');
        if (divider != text.npos) {
            const Size size{number(text.substr(0, divider)), number(text.substr(divider + 1))};
            if (valid(size)) return {0, size};
        }
    } else if (!stored.empty() && stored.back() == 'x') {
        const int times = number(stored.substr(0, stored.size() - 1));
        if (times && times <= max_multiplier) return {times, {}};
    }
    return {legacy_scale >= 1 && legacy_scale <= max_multiplier ? legacy_scale : default_multiplier, {}};
}
inline std::string size_label(Size size) { return std::to_string(size.w) + "x" + std::to_string(size.h); }
inline std::string encode(Choice choice) {
    if (choice.multiplier >= 1 && choice.multiplier <= max_multiplier) return std::to_string(choice.multiplier) + "x";
    return valid(choice.custom) ? "custom:" + size_label(choice.custom) : "custom";
}
inline std::string label(Choice choice) {
    const auto size = client_for(choice);
    if (choice.multiplier) return std::to_string(choice.multiplier) + "x (" + size_label(size) + ")";
    return valid(size) ? "Custom (" + size_label(size) + ")" : "Custom";
}
inline constexpr Size safe_fallback(Size available, int preferred = default_multiplier) {
    const int factor = std::min({preferred, available.w / base_client.w, available.h / base_client.h});
    if (factor > 0) return client_for({factor, {}});
    if (!valid(available)) return base_client;
    // Rare work areas smaller than 320x240 still get a centered 4:3 client that fits.
    const int w = std::min(available.w, int(std::min<long long>(available.w, 4LL * available.h / 3)));
    return {std::max(1, w), std::max(1, int(3LL * w / 4))};
}
}
