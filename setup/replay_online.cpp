#include "release_version.h"
#include "replay_online.h"
#include "replay_transport.h"
#include "preferences.h"
#include "../src/replay.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace setup {
namespace {
namespace fs = std::filesystem;
const std::string prefix = std::string(replay_server) + "/r/";
bool valid_id(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}
fs::path device_header(const fs::path& home, const std::string& code) {
    if (code.size() != 8 || code.find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789") != code.npos)
        throw LinkRequired("A verified pilot on this device is needed to upload saved scores.");
    return home / "pilot-devices" / code / "authorization";
}
}

bool has_local_pilot_link(const fs::path& home, const std::string& id, const std::string& code) {
    if (!valid_id(id)) return false;
    try {
        std::error_code error;
        return fs::is_regular_file(device_header(home, code), error) && !error;
    } catch (const LinkRequired&) {
        return false;
    }
}

std::string watch_replay_id(const std::string& uri) {
    if (uri.compare(0, sizeof(replay_watch_prefix) - 1, replay_watch_prefix) != 0) return {};
    auto id = uri.substr(sizeof(replay_watch_prefix) - 1);
    return valid_id(id) ? id : std::string{};
}

PilotLink start_pilot_device(fs::path home) {
    const auto body = transfer({"--request", "POST", "--header", std::string("X-Terra-Platform: ") + SDL_GetPlatform(),
                                std::string(replay_server) + "/api/pilot/device/start"}, 96);
    const auto code = body.substr(0, 8);
    const auto header = device_header(home, code);
    if (body.size() != 73 || body[8] != '\n' || body.find_first_not_of("0123456789abcdef", 9) != body.npos)
        throw std::runtime_error("Invalid device link from the pilot service.");
    fs::create_directories(header.parent_path().parent_path());
    if (!fs::create_directory(header.parent_path())) throw std::runtime_error("Please start a new device link.");
    // The container directory is private before any credential bytes are written.
#ifndef _WIN32
    fs::permissions(header.parent_path(), fs::perms::owner_all, fs::perm_options::replace);
#endif
    write_settings_file(header, "Authorization: Bearer " + body.substr(9) + "\n");
    return {code};
}

PilotLink create_native_pilot(fs::path home, std::string name) {
    if (!valid_board_name(name)) throw std::runtime_error("Enter a valid pilot name first.");
    Preferences profile(home / "pilot.ini");
    // Never replace an established owner. Old browser-pending codes are inert:
    // create uses a separate, new device grant and does not delete legacy data.
    if (!profile.get("pilot", "id", "").empty())
        throw std::runtime_error("An existing pilot is already attached to this profile.");
    auto code = profile.get(native_pilot_section, "code", "");
    const auto attempted = profile.get(native_pilot_section, "attempted_name", "");
    if (!attempted.empty() && attempted != name)
        throw std::runtime_error("Retry the same name to resolve the previous pilot creation.");
    if (code.empty()) {
        try { code = start_pilot_device(home).code; }
        catch (const RetryTransfer&) {
            throw PilotCreateError(PilotCreateIssue::Connection, "Could not connect. Check your connection and try again.");
        }
        profile.set(native_pilot_section, "code", code);
    }
    const auto header = device_header(home, code);
    if (!fs::is_regular_file(header)) {
        profile.set(native_pilot_section, "code", "");
        profile.set(native_pilot_section, "attempted_name", "");
        profile.save();
        throw std::runtime_error("Start a new pilot creation. The previous device grant is unavailable.");
    }
    // Save the exact request before contacting the create endpoint. Lost responses
    // use this same device grant and name instead of making another identity.
    profile.set(native_pilot_section, "attempted_name", name);
    profile.save();
    HttpReply reply;
    try {
        reply = transfer_http({"--request", "POST", "--header", "@" + header.u8string(),
                               "--header", "Content-Type: application/json", "--max-time", "15",
                               "--data-raw", "{\"name\":\"" + name + "\"}",
                               std::string(replay_server) + "/api/pilot/device/create"}, 200);
    } catch (const RetryTransfer&) {
        throw PilotCreateError(PilotCreateIssue::Connection, "Could not connect. Check your connection and retry the same name.");
    }
    if (reply.code == "200") {
        if (reply.body.size() <= 33 || reply.body[32] != '\n' || !valid_id(reply.body.substr(0, 32)) ||
            reply.body.substr(33) != name) throw PilotCreateError(PilotCreateIssue::Unconfirmed, "Could not verify the new pilot. Retry the same name.");
        return {code, reply.body.substr(0, 32), name};
    }
    if (reply.code == "401") {
        profile.set(native_pilot_section, "code", "");
        profile.set(native_pilot_section, "attempted_name", "");
        profile.save();
        throw PilotCreateError(PilotCreateIssue::Expired, "The device grant expired. Try creating the pilot again.");
    }
    if (reply.code == "409" && reply.body.rfind("That name is reserved.", 0) == 0) {
        profile.set(native_pilot_section, "attempted_name", "");
        profile.save();
        throw PilotCreateError(PilotCreateIssue::NameTaken, "That name is taken. Choose another name.");
    }
    if (reply.code == "429") throw PilotCreateError(PilotCreateIssue::Limit, "Too many new pilots right now. Retry when online.");
    if (reply.code == "404" || (reply.code == "503" && reply.body.rfind("Creating a pilot in this launcher is not available", 0) == 0)) {
        // If this was the first attempt, a known unavailable endpoint didn't
        // create an identity. Allow a fresh retry without reusing the grant.
        // Keep the same grant after any earlier ambiguous response.
        if (attempted.empty()) {
            profile.set(native_pilot_section, "code", "");
            profile.set(native_pilot_section, "attempted_name", "");
            profile.save();
        }
        throw PilotCreateError(PilotCreateIssue::Unavailable, "In-launcher pilot creation is not available yet. Sharing is still off.");
    }
    throw PilotCreateError(PilotCreateIssue::Unconfirmed, "Could not confirm pilot creation. Retry the same name when online.");
}

PilotLink rename_native_pilot(fs::path home, std::string id, std::string code, std::string name) {
    if (!valid_board_name(name)) throw PilotRenameError(PilotRenameIssue::Invalid, "Enter a valid new pilot name.");
    const Preferences profile(home / "pilot.ini");
    if (id != profile.get("pilot", "id", "") || code != profile.get("pilot", "device", "") ||
        !has_local_pilot_link(home, id, code))
        throw PilotRenameError(PilotRenameIssue::NotAuthorized, "This device could not verify the existing pilot.");
    const auto header = device_header(home, code);
    HttpReply reply;
    try {
        reply = transfer_http({"--request", "POST", "--header", "@" + header.u8string(),
                               "--header", "Content-Type: application/json", "--max-time", "15",
                               "--data-raw", "{\"id\":\"" + id + "\",\"name\":\"" + name + "\"}",
                               std::string(replay_server) + "/api/pilot/device/rename"}, 200);
    } catch (const RetryTransfer&) {
        throw PilotRenameError(PilotRenameIssue::Connection, "Could not confirm the change. Check your connection and retry the same name.");
    }
    if (reply.code == "401" || reply.code == "403")
        throw PilotRenameError(PilotRenameIssue::NotAuthorized, "This device could not verify the existing pilot.");
    if (reply.code == "409")
        throw PilotRenameError(PilotRenameIssue::NameTaken, "That name is taken. Choose another name.");
    if (reply.code == "400")
        throw PilotRenameError(PilotRenameIssue::Invalid, "Enter a valid new pilot name.");
    if (reply.code == "404" || reply.code == "410" || reply.code == "503")
        throw PilotRenameError(PilotRenameIssue::Unavailable, "Changing a pilot name is not available yet.");
    if (reply.code != "200" || reply.body != id + "\n" + name)
        throw PilotRenameError(PilotRenameIssue::Unconfirmed, "Could not verify the name change. Retry the same name.");
    return {std::move(code), std::move(id), std::move(name)};
}

PilotLink check_pilot_link(fs::path home, std::string code) {
    const auto header = device_header(home, code);
    if (!fs::is_regular_file(header)) return {code, {}, {}, true};
    try {
        const auto body = transfer({"--request", "POST", "--header", "@" + header.u8string(),
                                    std::string(replay_server) + "/api/pilot/device/status"}, 96);
        if (body == "pending") return {code};
        if (body.size() <= 33 || body[32] != '\n' || !valid_id(body.substr(0, 32)) ||
            !valid_board_name(body.substr(33))) throw std::runtime_error("Invalid linked pilot.");
        return {code, body.substr(0, 32), body.substr(33)};
    } catch (const LinkRequired&) { return {code, {}, {}, true}; }
}

static ReplayTransfer upload(fs::path path, std::string pilot, fs::path settings_file, bool automatic) {
    try {
        if (terra_replay::read(path).assisted_input)
            throw std::runtime_error("Automated recordings are for local playback only.");
        const Preferences settings(settings_file);
        if (automatic) pilot = settings.get("online", "board_name", "");
        if (!pilot.empty() && !valid_board_name(pilot))
            throw std::runtime_error("Use letters, numbers, spaces, dots, underscores or hyphens for your pilot name.");
        if (!settings.online_enabled("replay_uploads"))
            throw std::runtime_error("Replay uploads are off under Leaderboards > Pilot.");
        if (!pilot.empty() && !settings.online_enabled("score_uploads"))
            throw std::runtime_error("Score uploads are off under Leaderboards > Pilot.");
        if (automatic && (pilot.empty() || settings.score_queue().empty() ||
            path.parent_path().parent_path() != settings.score_queue()))
            throw std::runtime_error("Online highscore settings changed.");
        std::vector<std::string> args{"--header", "Content-Type: application/octet-stream", "--header", "X-Terra-Pilot: " + pilot};
        if (!pilot.empty()) {
            const Preferences identity(settings_file.parent_path() / "pilot.ini");
            const auto owner = identity.get("pilot", "id", "");
            if (!valid_id(owner)) throw LinkRequired("A verified pilot on this device is needed to upload saved scores.");
            const auto header = device_header(settings_file.parent_path(), identity.get("pilot", "device", ""));
            if (!fs::is_regular_file(header)) throw LinkRequired("A verified pilot on this device is needed to upload saved scores.");
            args.insert(args.end(), {"--header", "@" + header.u8string(), "--header", "X-Terra-Account: 1",
                                     "--header", "X-Terra-Owner: " + owner,
                                     "--header", std::string("X-Terra-Upload-Version: ") + terra_version});
            const auto version = automatic ? terra_replay::recorded_version(path) : "";
            if (!version.empty()) args.insert(args.end(), {"--header", "X-Terra-Game-Version: " + version});
        }
        const auto points = automatic ? terra_replay::reported_score(path) : 0;
        if (points) {
            args.insert(args.end(), {"--header", "X-Terra-Reported-Score: " + std::to_string(points)});
            const auto ship = terra_replay::reported_ship(path);
            if (ship) args.insert(args.end(), {"--header", "X-Terra-Reported-Ship: " + std::to_string(ship)});
        }
        args.insert(args.end(), {"--data-binary", "@" + path.u8string(), std::string(replay_server) + "/api/replays"});
        const auto id = transfer(std::move(args), 2048);
        if (!valid_id(id)) throw RetryTransfer("The server returned an invalid replay link.");
        return {prefix + id, {}, {}};
    } catch (const RetryTransfer& e) { return {{}, e.what(), {}, {}, true}; }
    catch (const std::exception& e) { return {{}, e.what(), {}}; }
}
ReplayTransfer share_online(fs::path path, std::string pilot, fs::path settings_file) {
    return upload(path, pilot, settings_file, false);
}

ReplayTransfer submit_pending_score(fs::path path, fs::path settings_file) {
    auto result = upload(path, {}, settings_file, true);
    if (!result.retry) {
        std::error_code ignored;
        fs::remove(path, ignored);
        fs::remove(path.parent_path(), ignored);
    }
    return result;
}

ReplayTransfer fetch_online(std::string link, fs::path home) {
    fs::path folder;
    try {
        size_t start = prefix.size();
        if (link.compare(0, start, prefix) != 0) {
            // Older launchers shared numeric HTTPS links. Import only the ID and
            // always fetch it from the public replay service.
            const auto path = link.find("/r/", 8);
            if (link.compare(0, 8, "https://") != 0 || path == std::string::npos || path == 8 ||
                link.find_first_not_of("0123456789.", 8) != path)
                throw std::runtime_error("Copy a ShmupDev replay link, then choose Import copied link.");
            start = path + 3;
        }
        auto id = link.substr(start);
        if (id.size() == 36 && id.substr(32) == ".tdr") id.resize(32);
        if (!valid_id(id)) throw std::runtime_error("The copied replay link is incomplete.");
        auto data = transfer({prefix + id + ".tdr"}, terra_replay::max_bytes);
        for (;;) {
            auto candidate = home / ("replay-import-" + std::to_string(SDL_GetPerformanceCounter()));
            if (fs::create_directory(candidate)) { folder = candidate; break; }
        }
        auto path = folder / (id + ".tdr");
        std::ofstream file(path, std::ios::binary);
        file.write(data.data(), data.size());
        file.close();
        if (!file) throw std::runtime_error("Could not save the downloaded replay.");
        terra_replay::read(path);
        return {{}, {}, path};
    } catch (const std::exception& e) {
        std::error_code ignored;
        if (!folder.empty()) fs::remove_all(folder, ignored);
        return {{}, e.what(), {}};
    }
}

fs::path online_replay_path(const OnlineRun& run, const fs::path& home) {
    return home / "replays" / "online" / run.id / ("Online - " + run.title() + ".tdr");
}

ReplayTransfer save_online_run(OnlineRun run, fs::path home) {
    fs::path staging;
    const auto check_edition = [&](const fs::path& path) {
        const auto tape = terra_replay::read(path);
        if (run.edition != BoardEdition::Unknown &&
            tape.arcade != (run.edition == BoardEdition::Arcade))
            throw std::runtime_error("The replay edition does not match this score.");
    };
    try {
        if (!valid_id(run.id)) throw std::runtime_error("Invalid online replay ID.");
        auto path = online_replay_path(run, home);
        // Both a website link and a leaderboard row identify the same recording by ID.
        if (fs::is_directory(path.parent_path())) {
            for (const auto& file : fs::directory_iterator(path.parent_path())) {
                if (file.path().extension() != ".tdr" || !file.is_regular_file()) continue;
                try {
                    check_edition(file.path());
                    return {{}, {}, {}, file.path()};
                } catch (const std::runtime_error&) {
                    // Fetch a fresh copy if the cached recording is damaged.
                }
            }
        }
        auto result = fetch_online(prefix + run.id, home);
        if (result.download.empty()) return result;
        staging = result.download.parent_path();
        check_edition(result.download);
        fs::create_directories(path.parent_path());
        fs::rename(result.download, path);
        std::error_code ignored;
        fs::remove(staging, ignored);
        return {{}, {}, {}, path};
    } catch (const std::exception& e) {
        std::error_code ignored;
        if (!staging.empty()) fs::remove_all(staging, ignored);
        return {{}, e.what(), {}, {}};
    }
}
}
