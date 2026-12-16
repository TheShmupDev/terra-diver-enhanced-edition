#include "settings_reset.h"
#include "../src/audio_buffer.h"
#include "preferences.h"
#include "wizard.h"
#include "../src/difficulty.h"
#include <SDL3/SDL_timer.h>
#include <array>
#include <exception>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;
namespace setup {
namespace {
bool listed(const std::string& key, std::initializer_list<std::string_view> known) {
    for (const auto name : known)
        if (key == name) return true;
    return false;
}

bool is_gamepad(const std::string& section) {
    constexpr std::string_view prefix = "gamepad ";
    return section == "gamepad" ||
        (section.size() == prefix.size() + 32 && section.compare(0, prefix.size(), prefix) == 0 &&
         section.find_first_not_of("0123456789abcdefABCDEF", prefix.size()) == section.npos);
}

bool overridden_by_player(const std::string& section, const std::string& key, bool launcher) {
    if (launcher)
        return section == "display" && listed(key, {"renderer", "output_resolution"});
    if (section == "display")
        return listed(key, {"rank_hud", "rank_units", "show_enemy_base_points", "show_enemy_awarded_points", "show_pickup_points", "show_boss_health", "show_enemy_health", "show_lock_on_points", "rank_hud_location", "next_extend", "next_extend_location", "fps_position", "credits_position", "p2_prompt_position",
            "hitboxes", "hitboxes_style", "vsync", "reflex", "reduce_input_delay", "early_sprites",
            "arcade_early_sprites", "preview_sprites", "picture_scale", "crt_filter",
            "fullscreen", "exclusive_fullscreen", "scale", "window_size"});
    if (section == "audio")
        return listed(key, {terra_audio::master.key, terra_audio::buffer_key, "menu_music", "music_volume", "effects_volume", "menu_volume"});
    if (section == "game")
        return listed(key, {"prevent_arcade_slowdown", "no_slowdown", "enhanced_no_slowdown", "enable_oubu",
            "saturn_oubu", "arcade_oubu", "enhanced_oubu", "arcade_quick_boot", "saturn_fast_loading",
            "scoring_fixes", "enhanced_bonus_step", "enhanced_bonus_cap", "enhanced_bomb_stock",
            terra_difficulty::key(true), terra_difficulty::key(false), "arcade_saturn_music", "arcade_saturn_bullets",
            "enhanced_saturn_music", "enhanced_saturn_bullets", "language"});
    if (section == "touch")
        return listed(key, {"controls", "style", "size", "menu_button"});
    if (is_gamepad(section) && listed(key, {"stick", "trigger"})) return true;
    if (section == "keyboard" || is_gamepad(section)) {
        for (int i = 0; i < Wizard::binding_count; ++i)
            if (key == Wizard::binding_key(i)) return true;
    }
    return false;
}

struct IniFile {
    bool exists = false;
    std::string bytes;
    fs::perms mode = fs::perms::unknown;
};

IniFile read_ini(const fs::path& path) {
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    const auto type = status.type();
    if (type == fs::file_type::not_found) return {};
    if (error || type != fs::file_type::regular)
        throw std::runtime_error("Settings are not an accessible regular file.");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Could not open settings.");
    std::ostringstream data;
    data << in.rdbuf();
    if (in.bad()) throw std::runtime_error("Could not read settings.");
    return {true, data.str(), status.permissions()};
}

// The game starts with its canonical settings then overlays this file. Removing
// overrides (including legacy aliases) lets both editions use those defaults.
// Keep every unrelated line exactly as it was, including unknown keys, duplicate
// sections, comments, CRLF and whether the original ends in a newline.
std::string without_overrides(const std::string& text, bool launcher) {
    std::string section, output;
    output.reserve(text.size());
    const char* nl = text.find("\r\n") == text.npos ? "\n" : "\r\n";
    bool game_defaults = launcher, audio_defaults = launcher;
    auto add_defaults = [&](bool game, bool section_exists) {
        auto& written = game ? game_defaults : audio_defaults;
        if (written) return;
        written = true;
        if (!output.empty() && output.back() != '\n') output += nl;
        if (!section_exists) output += std::string(game ? "[game]" : "[audio]") + nl;
        if (game) {
            // Reset both editions to their app defaults without touching guest saves.
            for (const bool arcade : {true, false})
                output += std::string(terra_difficulty::key(arcade)) + " = " +
                          std::to_string(terra_difficulty::application_default(arcade)) + nl;
        } else {
            // Use the launcher's initial master volume for both readers.
            output += std::string(terra_audio::master.key) + " = " +
                      std::to_string(terra_audio::master.initial) + nl;
        }
    };
    for (size_t start = 0; start < text.size();) {
        auto end = text.find('\n', start);
        if (end == text.npos) end = text.size();
        const auto line = trim(text.substr(start, end - start));
        bool keep = true, header = false;
        if (!line.empty() && line[0] == '[') {
            header = true;
            const auto close = line.find(']');
            section = close == line.npos ? "" : trim(line.substr(1, close - 1));
        } else if (!line.empty() && line[0] != ';' && line[0] != '#') {
            const auto equals = line.find('=');
            if (equals != line.npos)
                keep = !overridden_by_player(section, trim(line.substr(0, equals)), launcher);
        }
        if (end != text.size()) ++end;
        if (keep) output.append(text, start, end - start);
        if (header && section == "game") add_defaults(true, true);
        if (header && section == "audio") add_defaults(false, true);
        start = end;
    }
    add_defaults(true, false);
    add_defaults(false, false);
    return output;
}

struct Change {
    fs::path destination, replacement, backup;
    IniFile before;
    std::string after;
    bool installed = false;
};
}

void reset_game_settings(const fs::path& profile) {
    // Read and prepare both files before replacing either. Backups exist only
    // during the transaction, so a blocked second replacement can undo the first.
    std::array<Change, 2> changes{};
    changes[0].destination = profile / "settings.ini";
    changes[1].destination = profile / "launcher.ini";
    bool any_change = false;
    for (size_t i = 0; i < changes.size(); ++i) {
        auto& change = changes[i];
        change.before = read_ini(change.destination);
        change.after = without_overrides(change.before.bytes, i == 1);
        any_change |= change.after != change.before.bytes;
    }
    if (!any_change) return;
    const auto stage = profile / (".settings-reset-" + std::to_string(SDL_GetPerformanceCounter()));
    if (!fs::create_directory(stage)) throw std::runtime_error("Could not prepare the settings reset.");
    bool keep_backups = false;
    try {
#ifndef _WIN32
        fs::permissions(stage, fs::perms::owner_all);
#endif
        for (size_t i = 0; i < changes.size(); ++i) {
            auto& change = changes[i];
            if (change.after == change.before.bytes) continue;
            change.replacement = stage / (std::to_string(i) + ".next");
            change.backup = stage / (std::to_string(i) + ".previous");
            write_settings_file(change.replacement, change.after);
            if (change.before.exists) {
                write_settings_file(change.backup, change.before.bytes);
#ifndef _WIN32
                if (change.before.mode != fs::perms::unknown) {
                    fs::permissions(change.replacement, change.before.mode);
                    fs::permissions(change.backup, change.before.mode);
                }
#endif
            }
        }
        for (auto& change : changes) {
            if (change.replacement.empty()) continue;
            const auto current = read_ini(change.destination);
            if (current.exists != change.before.exists || current.bytes != change.before.bytes)
                throw std::runtime_error("Settings changed in another copy. Try again after closing it.");
            fs::rename(change.replacement, change.destination);
            change.installed = true;
        }
    } catch (...) {
        const auto failure = std::current_exception();
        for (auto i = changes.rbegin(); i != changes.rend(); ++i) {
            const auto& change = *i;
            if (!change.installed) continue;
            try {
                const auto after = read_ini(change.destination);
                if (!after.exists || after.bytes != change.after) {
                    keep_backups = true; // Another writer ran; don't overwrite their work.
                    continue;
                }
                if (change.before.exists) fs::rename(change.backup, change.destination);
                else fs::remove(change.destination);
            } catch (...) { keep_backups = true; }
        }
        if (keep_backups)
            throw std::runtime_error("Settings could not be restored. The previous settings are in " +
                                     stage.filename().u8string() + ".");
        std::error_code ignored;
        fs::remove_all(stage, ignored);
        std::rethrow_exception(failure);
    }
    std::error_code ignored;
    fs::remove_all(stage, ignored);
}
}
