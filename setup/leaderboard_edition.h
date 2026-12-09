#pragma once
#include <string_view>
namespace setup {
enum class BoardEdition { Unknown, Arcade, Saturn };
inline constexpr const char* board_edition_filters[] = {"all", "arcade", "saturn"};
inline constexpr const char* board_edition_labels[] = {"All editions", "Arcade", "Saturn"};
inline constexpr BoardEdition board_edition(std::string_view value) {
    return value == "arcade" || value == "stv" || value == "enhanced" ? BoardEdition::Arcade :
           value == "saturn" ? BoardEdition::Saturn : BoardEdition::Unknown;
}
inline constexpr BoardEdition combined_row_edition(std::string_view value) {
    return value == "arcade" ? BoardEdition::Arcade :
           value == "saturn" ? BoardEdition::Saturn : BoardEdition::Unknown;
}
inline constexpr const char* board_edition_name(BoardEdition edition) {
    return edition == BoardEdition::Arcade ? "Arcade" :
           edition == BoardEdition::Saturn ? "Saturn" : "Unknown edition";
}
// Choice 0 is Any for every filter. All-editions choices 1..9 are
// comparison buckets 0..8; edition-specific choices are raw levels 1..8.
inline constexpr int standard_difficulty_choice = 5; // bucket 4
inline constexpr const char* combined_difficulties[] = {
    "Any difficulty", "Saturn 1 only", "Arcade 1 / Saturn 2", "Arcade 2 / Saturn 3",
    "Arcade 3 / Saturn 4", "Standard (Arcade 4 / Saturn 5)", "Arcade 5 / Saturn 6",
    "Arcade 6 / Saturn 7", "Arcade 7 / Saturn 8", "Arcade 8 only",
};
inline constexpr int difficulty_for_request(int choice, int filter) {
    if (filter != 0) return choice;
    return choice - 1; // -1 represents Any on the combined API; 0 is real Saturn 1.
}
inline constexpr int transfer_difficulty_choice(int choice, int before, int after) {
    if (!choice || before == after) return choice;
    const int bucket = before == 0 || before == 2 ? choice - 1 : choice;
    if (after == 0) return bucket + 1;
    const int raw = bucket + (after == 2);
    return raw >= 1 && raw <= 8 ? raw : 0; // No matching level, never clamp.
}

}
