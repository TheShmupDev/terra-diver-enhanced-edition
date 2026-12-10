#include "launcher_update.h"
#include "release_version.h"
#include "system_curl.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <sstream>

namespace setup {
namespace fs = std::filesystem;
namespace {
constexpr char origin[] = "https://shmupdev.com/downloads/";
constexpr uint64_t manifest_limit = 4096;
constexpr uint64_t notes_limit = 2048;
constexpr Uint64 check_interval_ms = 5 * 60 * 1000;
constexpr uint64_t package_limit = 512ull * 1024 * 1024;

std::optional<std::array<unsigned, 3>> version(const std::string& value) {
    std::array<unsigned, 3> parts{};
    const char *p = value.data(), *end = p + value.size();
    for (unsigned i = 0; i < parts.size(); ++i) {
        auto [next, error] = std::from_chars(p, end, parts[i]);
        if (error != std::errc{} || (next - p > 1 && *p == '0')) return {};
        if (i == 2) return next == end ? std::optional(parts) : std::nullopt;
        if (next == end || *next != '.') return {};
        p = next + 1;
    }
    return {};
}
std::string installed_version(const fs::path& resources) {
    std::ifstream input(resources / "VERSION");
    std::string value;
    input >> value;
    return value;
}
}

std::optional<ReleasePackage> newer_package(const std::string& manifest, const std::string& installed,
                                            const std::string& name) {
    std::istringstream input(manifest);
    std::string latest;
    input >> latest;
    auto current = version(installed), offered = version(latest);
    if (!current || !offered) throw std::runtime_error("Invalid release version.");
    std::optional<ReleasePackage> result;
    for (std::string file; input >> file;) {
        uint64_t bytes;
        std::string hash;
        if (!(input >> bytes >> hash) || !bytes || bytes > package_limit || hash.size() != 64 ||
            hash.find_first_not_of("0123456789abcdef") != std::string::npos)
            throw std::runtime_error("Invalid release details.");
        if (file == name) {
            if (result) throw std::runtime_error("Ambiguous release details.");
            result = ReleasePackage{latest, name, hash, bytes};
        }
    }
    if (!result) throw std::runtime_error("This release has no package for your installation.");
    return *offered > *current ? result : std::nullopt;
}

std::vector<std::string> parse_release_notes(const std::string& text) {
    std::vector<std::string> notes;
    if (text.size() > notes_limit) return notes;
    std::istringstream input(text);
    for (std::string line; std::getline(input, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.rfind("- ", 0) != 0 || line.size() <= 2 || line.size() > 240 || notes.size() == 4 ||
            std::any_of(line.begin(), line.end(), [](unsigned char c) { return c < 32 || c == 127; }))
            return {};
        notes.push_back(line.substr(2));
    }
    return notes.size() >= 2 ? notes : std::vector<std::string>{};
}

std::string release_notes_url(const std::string& installed_or_offered, bool has_hosted_notes) {
    if (!version(installed_or_offered)) return {};
    if (has_hosted_notes)
        return std::string(origin) + "v" + installed_or_offered + "/terra-diver-release-notes.txt";
    return "https://github.com/TheShmupDev/terra-diver-enhanced-edition/releases/tag/v" + installed_or_offered;
}

LauncherUpdate::LauncherUpdate(const fs::path& profile, const fs::path& assets)
    : home(profile), resources(assets) {
    const auto changelog = resources / "terra-diver-release-notes.txt";
    std::error_code ec;
    if (fs::file_size(changelog, ec) <= notes_limit && !ec) {
        std::ifstream input(changelog, std::ios::binary);
        installed_notes = parse_release_notes({std::istreambuf_iterator<char>(input), {}});
    }
    const char *managed = SDL_getenv("RECOMPLAUNCHER");
    if ((managed && std::string_view(managed) == "1") || installed_version(resources) != terra_version) return;
    root = resources.lexically_normal();
    if (root.filename().empty()) root = root.parent_path();
#ifdef __APPLE__
    root = root.parent_path().parent_path();
    if (root.extension() != ".app") return;
#endif
    check();
}

void LauncherUpdate::clean() {
    std::error_code ec;
    if (!scratch.empty()) fs::remove_all(scratch, ec);
    scratch.clear();
}

void LauncherUpdate::stop_curl() {
    if (!curl) return;
    SDL_KillProcess(curl, true);
    SDL_WaitProcess(curl, true, nullptr);
    SDL_DestroyProcess(curl);
    curl = nullptr;
}

LauncherUpdate::~LauncherUpdate() {
    stop_curl();
    if (installation.valid()) installation.wait();
    clean();
}

void LauncherUpdate::fail(const std::string& reason) {
    state = State::Failed;
    message = reason;
    clean();
}

void LauncherUpdate::download(const std::string& url, const fs::path& output, uint64_t limit, int timeout) {
    // Use only the publisher's canonical HTTPS paths. Never follow an installer redirect.
    auto exe = system_curl(), path = output.u8string(), size = std::to_string(limit), seconds = std::to_string(timeout);
    const char* args[] = {exe.c_str(), "--disable", "--silent", "--fail", "--proto", "=https", "--connect-timeout",
        "5", "--max-time", seconds.c_str(), "--max-filesize", size.c_str(), "--output", path.c_str(), url.c_str(), nullptr};
    curl = start_curl(args, false);
    if (!curl) throw std::runtime_error("Could not start the system downloader.");
}

void LauncherUpdate::prepare_scratch() {
    clean();
    const auto candidate = home / ("launcher-update-" + std::to_string(SDL_GetPerformanceCounter()));
    if (!fs::create_directory(candidate)) throw std::runtime_error("Could not create an update folder.");
    scratch = candidate;
#ifndef _WIN32
    fs::permissions(scratch, fs::perms::owner_all);
#endif
}

void LauncherUpdate::check() {
    if (curl || busy()) return;
    next_check = SDL_GetTicks() + check_interval_ms;
    try {
        notes.clear();
        package.reset();
        prepare_scratch();
        state = State::Checking;
        download(std::string(origin) + "terra-diver-updates.txt", scratch / "release.txt", manifest_limit, 10);
    } catch (const std::exception& e) { fail(e.what()); }
}

void LauncherUpdate::upgrade() {
    if ((state != State::Available && state != State::Failed) || !package) return;
    if (fetching_notes) {
        stop_curl();
        fetching_notes = false;
    }
    try {
        prepare_scratch();
        fraction = 0;
        state = State::Downloading;
        download(std::string(origin) + "v" + package->version + "/" + package->name,
                 scratch / package->name, package->bytes, 900);
    } catch (const std::exception& e) { fail(e.what()); }
}

void LauncherUpdate::cancel_download() {
    if (state != State::Downloading || !curl) return;
    SDL_KillProcess(curl, true);
    SDL_WaitProcess(curl, true, nullptr);
    SDL_DestroyProcess(curl);
    curl = nullptr;
    clean();
    state = State::Available;
}

void LauncherUpdate::poll(Uint64 now) {
    try {
        if (state == State::Installing) {
            if (installation.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            installation.get();
#ifdef _WIN32
            // The helper owns the verified installer until the previous launcher exits.
            scratch.clear();
#endif
            state = State::Restart;
            return;
        }
        if (!curl) {
            if (next_check && now >= next_check &&
                (state == State::Current || (state == State::Failed && !package))) check();
            return;
        }
        if (fetching_notes) {
            int status = -1;
            if (!SDL_WaitProcess(curl, false, &status)) return;
            status = curl_exit_code(curl, status);
            SDL_DestroyProcess(curl);
            curl = nullptr;
            fetching_notes = false;
            std::error_code ec;
            const auto path = scratch / "notes.txt";
            if (!status && fs::file_size(path, ec) <= notes_limit && !ec) {
                std::ifstream input(path, std::ios::binary);
                notes = parse_release_notes({std::istreambuf_iterator<char>(input), {}});
            }
            clean();
            return;
        }
        const bool checking = state == State::Checking;
        auto path = scratch / (checking ? "release.txt" : package->name);
        std::error_code ec;
        auto size = fs::file_size(path, ec);
        if (!checking && !ec) fraction = std::min(1.f, float(size) / package->bytes);
        int status = -1;
        if (!SDL_WaitProcess(curl, false, &status)) return;
        status = curl_exit_code(curl, status);
        SDL_DestroyProcess(curl);
        curl = nullptr;
        if (status) throw std::runtime_error(checking ? "Could not check for updates." : "Download failed. Check your connection and free space.");
        size = fs::file_size(path);
        if (checking) {
            if (size > manifest_limit) throw std::runtime_error("Invalid release details.");
            std::ifstream input(path, std::ios::binary);
            std::string manifest{std::istreambuf_iterator<char>(input), {}};
            package = newer_package(manifest, terra_version, update_package_name(root));
            state = package ? State::Available : State::Current;
            if (package) {
                try {
                    download(release_notes_url(package->version, true),
                             scratch / "notes.txt", notes_limit, 3);
                    fetching_notes = true;
                    return;
                } catch (const std::exception&) {
                    // Release notes are optional for compatibility with older releases.
                }
            }
            clean();
        } else {
            if (size != package->bytes) throw std::runtime_error("The update download is incomplete.");
            if (installed_version(resources) != terra_version)
                throw std::runtime_error("Your installation changed. Reopen the launcher to check its version.");
            installation = std::async(std::launch::async, install_update, *package, scratch, root);
            state = State::Installing;
        }
    } catch (const std::exception& e) { fail(e.what()); }
}
}
