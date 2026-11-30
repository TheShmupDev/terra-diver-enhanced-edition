#pragma once

#include <filesystem>
#include <map>
#include <string>

namespace setup {
std::string trim(const std::string &text);
void write_settings_file(const std::filesystem::path &path, const std::string &data);

class Preferences {
    using Keys = std::map<std::string, std::string>;
    std::map<std::string, Keys> values, changes;
    std::filesystem::path path;

  public:
    explicit Preferences(std::filesystem::path file);
    std::string get(const std::string &section, const std::string &key, const std::string &fallback) const;
    void set(const std::string &section, const std::string &key, const std::string &value);
    void save();
};
} // namespace setup
