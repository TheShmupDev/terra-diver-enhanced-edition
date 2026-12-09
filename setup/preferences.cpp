#include "preferences.h"
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <iterator>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;
namespace setup {
std::string trim(const std::string &text) {
    auto first = text.find_first_not_of(" \t\r\n");
    return first == text.npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}
bool valid_board_name(const std::string& name) {
    return !name.empty() && name.size() <= 20 && trim(name) == name &&
           name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") == name.npos;
}

fs::path Preferences::score_queue() const {
    const auto id = get("online", "automatic_scores", "");
    if (!online_enabled("score_uploads") || !online_enabled("replay_uploads") ||
        !valid_board_name(get("online", "board_name", "")) || id.empty() || id.size() > 20 ||
        id.find_first_not_of("0123456789") != id.npos) return {};
    return path.parent_path() / "pending-scores" / id;
}

std::string Preferences::leaderboard_name() const {
    const auto name = get("online", "board_name", "");
    if (valid_board_name(name)) return name;
    const auto legacy = get("replays", "pilot", "");
    return valid_board_name(legacy) ? legacy : "";
}

// The numeric suffix makes accidental shared leaderboard names less common.
std::string suggest_pilot() {
    static constexpr const char* callsigns[] = {"Cosmic", "Lunar", "Orbital", "Solar", "Turbo", "Silver",
        "Amber", "Nova", "Neon", "Crimson", "Golden", "Copper", "Stray", "Polar", "Lucky", "Silent"};
    static constexpr const char* craft[] = {"Comet", "Falcon", "Kestrel", "Wasp", "Heron", "Sparrow",
        "Badger", "Mantis", "Lynx", "Kite", "Raven", "Finch", "Orca", "Gecko", "Moth", "Swift"};
    return std::string(callsigns[SDL_rand(std::size(callsigns))]) + " " +
           craft[SDL_rand(std::size(craft))] + std::to_string(1000 + SDL_rand(9000));
}

void Preferences::initialize_leaderboard_defaults(bool generate_local_name) {
    for (const char* key : {"automatic_scores", "score_uploads", "replay_uploads"})
        if (!get("online", key, "").empty()) return;
    set("online", "leaderboard_onboarding", "offer");
    const auto name = leaderboard_name();
    save_leaderboard_profile(false, generate_local_name && name.empty() ? suggest_pilot() : name);
}

void Preferences::save_leaderboard_profile(bool enabled, const std::string& name) {
    if ((enabled || !name.empty()) && !valid_board_name(name))
        throw std::runtime_error("Enter a leaderboard name of up to 20 letters, numbers, spaces, dots, underscores or hyphens.");
    auto next = *this;
    const bool first = get("online", "automatic_scores", "").empty();
    const bool was_enabled = !score_queue().empty();
    if (first || enabled != was_enabled) {
        std::string id = "off";
        if (enabled) {
            const auto root = path.parent_path() / "pending-scores";
            fs::create_directories(root);
            do { id = std::to_string(SDL_GetPerformanceCounter()); }
            while (!fs::create_directory(root / id));
        }
        next.set("online", "automatic_scores", id);
        next.set("online", "replay_uploads", enabled ? "true" : "false");
        next.set("online", "score_uploads", enabled ? "true" : "false");
    }
    if (enabled && next.get("online", "leaderboard_onboarding", "") == "offer")
        next.set("online", "leaderboard_onboarding", "joined");
    next.set("online", "board_name", name);
    next.set("replays", "pilot", name);
    next.save();
    *this = std::move(next);
}

void write_settings_file(const fs::path &path, const std::string &data) {
    auto temp = path;
    temp += "." + std::to_string(SDL_GetPerformanceCounter()) + ".new";
    std::ofstream out(temp, std::ios::binary);
    out << data;
    out.close();
    if (!out)
        throw std::runtime_error("Could not save your choices. Check the available storage and try again.");
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
        fs::remove(temp, ec);
        throw std::runtime_error(
            "Could not update your settings. Close any other copy of the game and try again.");
    }
}
static std::string section_name(const std::string &line_text) {
    return line_text.size() > 2 && line_text.front() == '[' && line_text.back() == ']'
               ? line_text.substr(1, line_text.size() - 2)
               : "";
}

Preferences::Preferences(fs::path file) : path(std::move(file)) {
    std::ifstream input(path);
    std::string section;
    for (std::string line; std::getline(input, line);) {
        auto line_text = trim(line), header = section_name(line_text);
        if (!header.empty()) {
            section = header;
            continue;
        }
        auto separator = line_text.find('=');
        if (!line_text.empty() && line_text[0] != ';' && line_text[0] != '#' && separator != line_text.npos)
            values[section][trim(line_text.substr(0, separator))] = trim(line_text.substr(separator + 1));
    }
}
std::string Preferences::get(const std::string &section, const std::string &key,
                             const std::string &fallback) const {
    auto section_it = values.find(section);
    if (section_it != values.end()) {
        auto key_it = section_it->second.find(key);
        if (key_it != section_it->second.end())
            return key_it->second;
    }
    return fallback;
}
void Preferences::set(const std::string &section, const std::string &key, const std::string &value) {
    values[section][key] = changes[section][key] = value;
}
// Update keys in place so unknown settings, controller profiles and comments survive setup.
void Preferences::save() {
    auto pending = changes;
    std::ifstream input(path);
    std::ostringstream output;
    std::string section;
    auto append_new_keys = [&] {
        auto section_it = pending.find(section);
        if (section_it != pending.end()) {
            for (const auto &[key, value] : section_it->second)
                output << key << " = " << value << "\n";
            pending.erase(section_it);
        }
    };
    for (std::string line; std::getline(input, line);) {
        std::string line_text = trim(line), header = section_name(line_text);
        if (!header.empty()) {
            append_new_keys();
            section = header;
        }
        auto separator = line_text.find('=');
        auto section_it = pending.find(section);
        if (separator != line_text.npos && section_it != pending.end()) {
            auto key = trim(line_text.substr(0, separator));
            auto value = section_it->second.find(key);
            if (value != section_it->second.end()) {
                line = key + " = " + value->second;
                section_it->second.erase(value);
            }
        }
        output << line << "\n";
    }
    append_new_keys();
    for (auto &new_section : pending)
        if (!new_section.second.empty()) {
            output << "\n[" << new_section.first << "]\n";
            for (auto &entry : new_section.second)
                output << entry.first << " = " << entry.second << "\n";
        }
    input.close();
    write_settings_file(path, output.str());
    changes.clear();
}

} // namespace setup
