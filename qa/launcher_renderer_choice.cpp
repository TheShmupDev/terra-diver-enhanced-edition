#include "../setup/renderer_preference.h"
#include "../setup/output_resolution.h"
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
namespace choice = setup::renderer_preference;
namespace output = setup::output_resolution;

static bool child_has(const fs::path& binary, const std::string& expected,
                      output::Mode resolution = output::native_mode, const std::string& expected_output = "") {
    auto child = std::unique_ptr<SDL_Environment, decltype(&SDL_DestroyEnvironment)>(
        SDL_CreateEnvironment(true), SDL_DestroyEnvironment);
    if (!child || !output::configure_child_mode(child.get(), resolution)) return false;
    const auto executable = binary.u8string();
    const char* args[] = {executable.c_str(), "--check-child", expected.c_str(), expected_output.c_str(), nullptr};
    auto props = SDL_CreateProperties();
    if (!props) return false;
    const bool configured = SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args) &&
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, child.get());
    auto* process = configured ? SDL_CreateProcessWithProperties(props) : nullptr;
    SDL_DestroyProperties(props);
    if (!process) return false;
    int status = 1;
    const bool finished = SDL_WaitProcess(process, true, &status);
    SDL_DestroyProcess(process);
    return finished && status == 0;
}

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "--check-child") {
        const auto renderer = SDL_getenv(SDL_HINT_RENDER_DRIVER);
        const auto resolution = SDL_getenv(output::env_key);
        return std::string_view(renderer ? renderer : "") != argv[2] ||
            std::string_view(resolution ? resolution : "") != argv[3];
    }

    const auto folder = fs::temp_directory_path() / ("terra-renderer-" + std::to_string(SDL_GetPerformanceCounter()));
    fs::create_directory(folder);
    struct DeleteFolder {
        const fs::path& path;
        ~DeleteFolder() { std::error_code ignored; fs::remove_all(path, ignored); }
    } cleanup{folder};
    if (choice::load(folder) != 0 || fs::exists(folder / "launcher.ini") ||
        output::load_mode(folder) != output::native_mode || !output::configure_child_mode(nullptr, output::native_mode) ||
        output::configure_child_mode(nullptr, terra_output::full_hd))
        return 1;
    {
        std::ofstream settings(folder / "launcher.ini");
        settings << "[display]\nrenderer = unsupported\noutput_resolution = 3840x2160\nother_setting = keep\n";
    }
    if (choice::load(folder) != 0 || output::load_mode(folder) != output::Mode{3840,2160} ||
        terra_output::parse_mode("1080") != output::native_mode || terra_output::parse_mode("1080P") != output::native_mode ||
        terra_output::parse_mode("1920x1080") != terra_output::full_hd) return 2;
    if (choice::startup_driver(0, false) || choice::startup_driver(1, true) ||
        std::string_view(choice::startup_driver(1, false)) != "direct3d11" ||
        std::string_view(choice::startup_driver(2, false)) != "opengl" ||
        choice::active_label("direct3d11") != "Direct3D 11" ||
        choice::active_label("software") != "Software") return 13;
    const auto binary = fs::absolute(fs::u8path(argv[0]));
    // Only this test process gets an OS-level value to simulate launch from a shell.
    if (SDL_setenv_unsafe(SDL_HINT_RENDER_DRIVER, "external", 1) != 0) return 3;
    for (int index : {0, 2, 1, 0}) {
        choice::save(folder, index);
        const auto reopened = choice::load(folder);
        const auto current = SDL_getenv_unsafe(SDL_HINT_RENDER_DRIVER);
        if (reopened != index || !choice::external_override() ||
            choice::startup_driver(reopened, choice::external_override()) || !child_has(binary, "external") || !current ||
            std::string_view(current) != "external") return 4;
    }
    const setup::Preferences launcher(folder / "launcher.ini");
    if (launcher.get("display", "other_setting", "") != "keep" || fs::exists(folder / "settings.ini")) return 5;
    if (SDL_unsetenv_unsafe(SDL_HINT_RENDER_DRIVER) != 0 ||
        !child_has(binary, "")) return 6;

    // These graphics controls share a launcher INI but update only their key.
    choice::save(folder, 2);
    output::save_mode(folder, terra_output::full_hd);
    if (choice::load(folder) != 2 || output::load_mode(folder) != terra_output::full_hd) return 7;
    choice::save(folder, 0);
    if (output::load_mode(folder) != terra_output::full_hd) return 8;
    if (SDL_setenv_unsafe(output::env_key, "1080p", 1) != 0 ||
        !child_has(binary, "", output::load_mode(folder), "1920x1080")) return 9;
    output::save_mode(folder, output::native_mode);
    if (output::load_mode(folder) != output::native_mode ||
        !child_has(binary, "", output::load_mode(folder))) return 10;
    output::save_mode(folder, {320,240});
    if (!child_has(binary, "", output::load_mode(folder), "320x240")) return 12;
    const auto inherited = SDL_getenv_unsafe(output::env_key);
    if (!inherited || std::string_view(inherited) != "1080p") return 11;
    return 0;
}
