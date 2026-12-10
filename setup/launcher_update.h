#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace setup {
struct ReleasePackage {
    std::string version, name, sha256;
    uint64_t bytes;
};
std::optional<ReleasePackage> newer_package(const std::string& manifest, const std::string& installed,
                                          const std::string& name);
std::vector<std::string> parse_release_notes(const std::string& text);
std::string release_notes_url(const std::string& installed_or_offered, bool has_hosted_notes);
std::string update_package_name(const std::filesystem::path& root);
void install_update(const ReleasePackage& package, const std::filesystem::path& scratch,
                    const std::filesystem::path& root);

class LauncherUpdate {
public:
    enum class State { Unpackaged, Checking, Current, Available, Downloading, Installing, Failed, Restart };
    LauncherUpdate(const std::filesystem::path& home, const std::filesystem::path& resources);
    ~LauncherUpdate();
    void check();
    void upgrade();
    void poll(Uint64 now = SDL_GetTicks());
    bool startup_pending() const { return state == State::Checking || fetching_notes; }
    std::vector<std::string> notes, installed_notes;
    void cancel_download();
    bool busy() const { return state == State::Downloading || state == State::Installing; }
    State state = State::Unpackaged;
    std::string message;
    std::optional<ReleasePackage> package;
    float fraction = 0;
private:
    std::filesystem::path home, resources, root, scratch;
    SDL_Process* curl = nullptr;
    bool fetching_notes = false;
    Uint64 next_check = 0;
    void stop_curl();
    std::future<void> installation;
    void download(const std::string& url, const std::filesystem::path& output, uint64_t limit, int timeout);
    void prepare_scratch();
    void clean();
    void fail(const std::string& reason);
};
}
