#pragma once
#include "replay_board.h"
#include <filesystem>
#include <string>
#include <stdexcept>

namespace setup {
inline constexpr char replay_watch_prefix[] = "terradiver://watch/";
std::string watch_replay_id(const std::string& uri);

struct ReplayTransfer {
    std::string link, error;
    std::filesystem::path download, saved;
    bool retry = false;
};
struct PilotLink {
    std::string code, id, name;
    bool expired = false;
};
// Display-only check: no credential content is read and no request is sent.
bool has_local_pilot_link(const std::filesystem::path& home, const std::string& id, const std::string& code);
inline constexpr char native_pilot_section[] = "native_pilot_creation";
enum class PilotCreateIssue { NameTaken, Connection, Unavailable, Expired, Limit, Unconfirmed };
struct PilotCreateError : std::runtime_error {
    PilotCreateIssue issue;
    PilotCreateError(PilotCreateIssue kind, const char* message) : std::runtime_error(message), issue(kind) {}
};
PilotLink create_native_pilot(std::filesystem::path home, std::string name);
enum class PilotRenameIssue { NameTaken, Connection, Unavailable, NotAuthorized, Invalid, Unconfirmed };
struct PilotRenameError : std::runtime_error {
    PilotRenameIssue issue;
    PilotRenameError(PilotRenameIssue kind, const char* message) : std::runtime_error(message), issue(kind) {}
};
PilotLink rename_native_pilot(std::filesystem::path home, std::string id, std::string code, std::string name);
PilotLink start_pilot_device(std::filesystem::path home);
PilotLink check_pilot_link(std::filesystem::path home, std::string code);
ReplayTransfer share_online(std::filesystem::path path, std::string pilot, std::filesystem::path settings_file);
ReplayTransfer submit_pending_score(std::filesystem::path path, std::filesystem::path settings_file);
std::filesystem::path online_replay_path(const OnlineRun& run, const std::filesystem::path& home);
ReplayTransfer save_online_run(OnlineRun run, std::filesystem::path home);
ReplayTransfer fetch_online(std::string link, std::filesystem::path home);
}
