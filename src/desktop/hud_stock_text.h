#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace terra_hud_stock {
struct Tiles { int first, count; };
inline constexpr bool blank(char ch) { return ch == ' ' || ch == '\0'; }
inline constexpr bool numeric(char ch) { return ch >= '0' && ch <= '9'; }

// Arcade and Saturn move the NBG3 tilemap between stages while keeping
// the same HUD glyphs at 0x74000 and the same on-screen slots.
inline constexpr bool hud_tilemap(uint32_t base) {
    return base == 0x72000 || // Stages 1, 5 and 6
           base == 0x42000 || // Stage 2
           base == 0x5e000 || // Stage 3
           base == 0x6e000;   // Stage 4
}

// Both editions right-align eight or more digits in ten cells below HI-SCORE.
inline constexpr Tiles score_slot{16, 10};
using ScoreDigits = std::array<char, score_slot.count>;
inline ScoreDigits online_best{};

inline constexpr ScoreDigits score_digits(uint32_t points) {
    ScoreDigits digits{};
    if (!points) return digits;
    for (int i = score_slot.count - 1; i >= 0; --i) {
        digits[i] = points || i >= 2 ? char('0' + points % 10) : ' ';
        points /= 10;
    }
    return digits;
}

inline constexpr bool high_score_slot(std::string_view heading, std::string_view values) {
    if (heading.size() != 44 || values.size() != 44 || heading.substr(18, 8) != "HI-SCORE") return false;
    const auto score = values.substr(score_slot.first, score_slot.count);
    const auto first = score.find_first_not_of(' ');
    return first <= 2 && score.find_first_not_of("0123456789", first) == score.npos;
}

inline constexpr std::optional<Tiles> credits(std::string_view chars) {
    // Known text on the original centered footer. Do not match other phrases
    // merely because they contain a number or start with similar letters.
    const int n = int(chars.size()), middle = n/2;
    std::optional<Tiles> found;
    for (int i = middle-8; i <= middle-2; ++i) {
        if (i < 1 || i+9 >= n || !blank(chars[i-1])) continue;
        if (chars.substr(i,6) != "CREDIT") continue;
        int p = i+6;
        if (chars[p] == 'S') ++p;
        if (chars[p++] != ' ') continue;
        if (chars[p] == ' ') ++p; // Some native settings right-align one digit.
        const int digits = p;
        while (p < n && numeric(chars[p])) ++p;
        if (p-digits < 1 || p-digits > 3 || p == n || !blank(chars[p])) continue;
        if (i > middle || p < middle || found) return std::nullopt;
        found = Tiles{i,p-i};
    }
    return found;
}

// Both flashing messages are pictures, with consecutive 8x8 patterns in
// the second seat's score row. Match the complete artwork at its native slot.
using PatternRow = std::array<int, 44>;
inline constexpr std::optional<Tiles> player2_prompt_art(const PatternRow& patterns) {
    const auto matches = [&](Tiles run, int first_pattern) {
        for (int i = 0; i < run.count; ++i)
            if (patterns[run.first+i] != first_pattern+i) return false;
        return true;
    };
    constexpr Tiles start{30,12}, insert_coins{31,10};
    if (matches(start, 0x109)) return start;
    if (matches(insert_coins, 0xb7)) return insert_coins;
    return std::nullopt;
}

inline constexpr std::optional<Tiles> player2_prompt(std::string_view chars) {
    // Only standalone matching words in the second seat's side of row 1.
    const int n = int(chars.size());
    for (int i = n*3/5; i < n; ++i) {
        if (i <= 0) continue;
        const int match = chars.substr(i,18) == "PRESS START BUTTON" ? 18 :
                          chars.substr(i,11) == "PRESS START" ? 11 :
                          chars.substr(i,9) == "GAME OVER" ? 9 : 0;
        if (!match || i+match > n || (i+match < n && !blank(chars[i+match]))) continue;
        if (blank(chars[i-1])) return Tiles{i, match};
        // A full-width Press Start can touch the separate eight-tile
        // HI-SCORE number. Accept only this exact seat cell boundary,
        // exact complete prompt and a genuine run of eight preceding digits.
        if (n==44 && i==26 && match==18) {
            bool score=true;
            for (int col=18; col<26; ++col) score &= numeric(chars[col]);
            if (score) return Tiles{i, match};
        }
    }
    return std::nullopt;
}
} // namespace terra_hud_stock

namespace terra_hud_stock {
// Progressive 352x224 in both authentic editions. Do not guess offsets in an
// unrecognized native mode. Only capture when the corresponding setting differs.
inline constexpr int width = 352, height = 224, rows = 8;
inline constexpr int max_width = 144;
struct Cut {
    int x{}, y{}, w{};
    std::array<uint32_t, max_width*rows> before{}, behind{};
    std::array<uint8_t, max_width*rows> ink{};
    unsigned complete{};
    std::array<char,max_width/8+1> label{};
    bool ready(int w_, int h_) const {
        return w_ == width && h_ == height && w > 0 && complete == 0xff;
    }
    bool any_rows(int w_, int h_) const {
        return w_ == width && h_ == height && w > 0 && complete != 0;
    }
    void reset() { w = 0; complete = 0; }
};
inline bool request_credits{}, request_prompt{};
inline Cut credits_cut{}, prompt_cut{};
inline uint64_t capture_field = UINT64_MAX;
inline void begin_field(uint64_t field) {
    if ((!request_credits && !request_prompt) || field == capture_field) return; // ST-V can revisit row zero after the footer.
    capture_field = field;
    credits_cut.reset();
    prompt_cut.reset();
}
} // namespace terra_hud_stock
