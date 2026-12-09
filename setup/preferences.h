#pragma once

#include <filesystem>
#include <map>
#include <string>

namespace setup {
std::string trim(const std::string &text);
std::string suggest_pilot();
bool valid_board_name(const std::string& name);
void write_settings_file(const std::filesystem::path &path, const std::string &data);

class Preferences {
    using Keys = std::map<std::string, std::string>;
    std::map<std::string, Keys> values, changes;
    std::filesystem::path path;

  public:
    explicit Preferences(std::filesystem::path file);
    std::string get(const std::string &section, const std::string &key, const std::string &fallback) const;
    bool online_enabled(const char *key) const { return get("online", key, "false") == "true"; }
    std::filesystem::path score_queue() const;
    std::string leaderboard_name() const;
    void initialize_leaderboard_defaults(bool generate_local_name = false);
    void save_leaderboard_profile(bool enabled, const std::string& name);
    void set(const std::string &section, const std::string &key, const std::string &value);
    void save();
};
} // namespace setup
