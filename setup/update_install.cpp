#include "launcher_update.h"
#include "release_version.h"
#include "system_curl.h"
#include <fstream>
#include <memory>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#ifdef __APPLE__
#include <stdio.h>
#else
#include <linux/fs.h>
#include <sys/syscall.h>
#endif
#endif

namespace setup {
namespace fs = std::filesystem;
namespace {
constexpr char title[] = "Terra Diver Enhanced Edition";
constexpr char deb_root[] = "/opt/terra-diver-enhanced-edition";
std::string read_version(const fs::path& p) {
    std::ifstream input(p);
    std::string result;
    input >> result;
    return result;
}
using Process = std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)>;
Process start(const std::vector<std::string>& args, bool capture = false) {
    std::vector<const char*> argv;
    for (const auto& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    Process child(start_curl(argv.data(), capture), SDL_DestroyProcess);
    if (!child) throw std::runtime_error("Could not start the update tool.");
    return child;
}
#ifndef _WIN32
std::string run(const std::vector<std::string>& args, const char* error) {
    auto child = start(args, true);
    int status = -1;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> data(SDL_ReadProcess(child.get(), &size, &status), SDL_free);
    if (status != 0) throw std::runtime_error(error);
    return data ? std::string(static_cast<const char*>(data.get()), size) : std::string{};
}
struct WorkDir {
    fs::path path;
    explicit WorkDir(const fs::path& parent) {
        std::string pattern = (parent / ".terra-upgrade-XXXXXX").string();
        if (!mkdtemp(pattern.data()))
            throw std::runtime_error("Cannot update this location. Move the installation to a writable folder and retry.");
        path = pattern;
    }
    ~WorkDir() { std::error_code ec; fs::remove_all(path, ec); }
};
#endif
}

std::string update_package_name(const fs::path& root) {
#ifdef _WIN32
    return "Terra-Diver-Enhanced-Edition-Windows-x64.exe";
#elif defined(__APPLE__)
    return "Terra-Diver-Enhanced-Edition-Mac-Apple-Silicon.dmg";
#else
    return root == deb_root ? "Terra-Diver-Enhanced-Edition-Linux-x64.deb" : "Terra-Diver-Enhanced-Edition-Linux-x64.tar.gz";
#endif
}

void install_update(const ReleasePackage& package, const fs::path& scratch, const fs::path& root) {
    const auto archive = (scratch / package.name).u8string();
#ifdef _WIN32
    fs::copy_file(root / "upgrade.ps1", scratch / "upgrade.ps1");
    auto system_files = fs::u8path(system_curl()).parent_path();
    auto helper = start({(system_files / "WindowsPowerShell/v1.0/powershell.exe").u8string(),
        "-NoLogo", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned", "-File", (scratch / "upgrade.ps1").u8string(),
        root.u8string(), archive, package.sha256, terra_version, package.version, std::to_string(GetCurrentProcessId())});
    // Keep the launcher open until the helper has verified the download and acquired our process handle.
    while (!fs::exists(scratch / "ready")) {
        if (SDL_WaitProcess(helper.get(), false, nullptr)) {
            std::ifstream error(scratch / "error.txt");
            std::string detail;
            std::getline(error, detail);
            throw std::runtime_error(detail.empty() ? "Could not start the Windows upgrade helper." : detail);
        }
        SDL_Delay(60);
    }
#else
    struct Lock {
        int fd;
        ~Lock() { if (fd >= 0) close(fd); }
    } lock{open((scratch.parent_path() / "launcher-update.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600)};
    if (lock.fd < 0 || flock(lock.fd, LOCK_EX | LOCK_NB) != 0)
        throw std::runtime_error("Another launcher is installing an update.");
#ifdef __APPLE__
    const auto marker = fs::path("Contents/Resources/VERSION");
    const auto hash = run({"/usr/bin/shasum", "-b", "-a", "256", archive}, "Could not verify the download.");
#else
    const auto marker = fs::path("VERSION");
    const auto hash = run({"/usr/bin/sha256sum", "--", archive}, "Could not verify the download.");
#endif
    if (hash.substr(0, 65) != package.sha256 + " ") throw std::runtime_error("The update failed its integrity check.");
    if (read_version(root / marker) != terra_version)
        throw std::runtime_error("Your installation changed. Reopen the launcher.");
#ifdef __APPLE__
    WorkDir stage(root.parent_path());
    const auto mount = scratch / "volume";
    fs::create_directory(mount);
    run({"/usr/bin/hdiutil", "attach", "-readonly", "-nobrowse", "-noautoopen", "-mountpoint", mount.string(), archive},
        "Could not open the update disk image.");
    const auto replacement = stage.path / "Updated.app";
    try {
        run({"/usr/bin/ditto", (mount / (std::string(title) + ".app")).string(), replacement.string()},
            "Could not stage the update. Check free space and try again.");
    } catch (...) {
        run({"/usr/bin/hdiutil", "detach", "-force", mount.string()}, "Could not eject the update disk image.");
        throw;
    }
    run({"/usr/bin/hdiutil", "detach", mount.string()}, "Could not eject the update disk image.");
    run({"/usr/bin/codesign", "--verify", "--deep", "--strict", replacement.string()}, "The updated app failed verification.");
    if (read_version(replacement / marker) != package.version ||
        renamex_np(replacement.c_str(), root.c_str(), RENAME_SWAP) != 0)
        throw std::runtime_error("Could not replace the app. Check the install location and permissions.");
#else
    if (root == deb_root) {
        if (run({"/usr/bin/dpkg-deb", "--field", archive, "Package"}, "Invalid Debian package.") != "terra-diver-enhanced-edition\n" ||
            run({"/usr/bin/dpkg-deb", "--field", archive, "Version"}, "Invalid Debian package.") != package.version + "\n")
            throw std::runtime_error("The Debian package does not match the release.");
        run({"/usr/bin/pkexec", "/usr/bin/dpkg", "--install", archive}, "The system package installation was cancelled or failed.");
        return;
    }
    if (root.filename() != "app" || !fs::is_symlink(root.parent_path() / title))
        throw std::runtime_error("Extract the complete portable installation to update it.");
    WorkDir stage(root.parent_path());
    run({"/usr/bin/tar", "-xzf", archive, "--no-same-owner", "-C", stage.path.string()}, "Could not unpack the update.");
    const auto replacement = stage.path / title / "app";
    if (read_version(replacement / marker) != package.version || access((replacement / title).c_str(), X_OK) != 0 ||
        syscall(SYS_renameat2, AT_FDCWD, replacement.c_str(), AT_FDCWD, root.c_str(), RENAME_EXCHANGE) != 0)
        throw std::runtime_error("Could not replace the portable installation. Check folder permissions and filesystem support.");
#endif
#endif
}
}
