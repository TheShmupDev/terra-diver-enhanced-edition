#include "wizard.h"
#include "launcher_dpi.h"
#include "../src/desktop/launcher_menu.h"
#include "inter_regular.h"
#include "launcher_jp.h"
#include "oubu_glyph.h"
#include "../src/desktop/app_identity.h"
#include "../src/desktop/edition_font.h"
#include "wizard_widgets.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL_main.h>
#include <stdexcept>
#ifndef _WIN32
#include <unistd.h>
#endif

using namespace setup;

int main(int argc, char **argv) {
    try {
        // Old desktop shortcuts may still carry this flag. Open the launcher instead.
        const bool legacy_shortcut = argc == 2 && std::string_view(argv[1]) == "--play-enhanced";
        std::string watch_id;
        if (argc == 2) watch_id = watch_replay_id(argv[1]);  // Linux desktop entry
        if (argc == 3 && std::string_view(argv[1]) == "--watch-replay") watch_id = watch_replay_id(argv[2]);
        if (argc > 1 && !legacy_shortcut && watch_id.empty()) return 2;
        terra_set_app_identity();
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
            throw std::runtime_error(
                "The setup window could not open. Check that your display is connected.");
        auto paths = setup_paths();
        bool upgraded = false;
        SDL_Window *window = SDL_CreateWindow(terra_game_title, launcher_layout::preferred_width, launcher_layout::preferred_height,
                                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
        if (!window)
            throw std::runtime_error("The setup window could not open.");
        SDL_SetWindowMinimumSize(window, launcher_layout::min_width, launcher_layout::min_height);
        SDL_Renderer *renderer = SDL_CreateRenderer(window, nullptr);
        if (!renderer)
            throw std::runtime_error("Could not start the setup display.");
        SDL_SetRenderVSync(renderer, 1);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        auto &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        if (fs::exists(paths.font))
            io.Fonts->AddFontFromFileTTF(paths.font.u8string().c_str(), 19);
        else {
            ImFontConfig font;
            font.FontDataOwnedByAtlas = false;
            io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(inter_regular), sizeof(inter_regular), 19, &font);
        }
        // Bundled and installed Inter fonts omit Latin Extended; merge the Ō glyph
        // into the regular launcher font before adding the separate title font.
        ImFontConfig accent;
        accent.FontDataOwnedByAtlas = false;
        accent.MergeMode = true;
        io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(terra_launcher_accent),
                                       sizeof(terra_launcher_accent), 19, &accent);
        // Japanese copy and common file-name characters use a bundled font
        // subset, independent of the desktop's installed language or fonts.
        ImFontConfig japanese;
        japanese.FontDataOwnedByAtlas = false;
        japanese.MergeMode = true;
        io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(terra_launcher_jp),
                                       sizeof(terra_launcher_jp), 19, &japanese);
        auto* enhanced_font = terra_edition_font();
        auto &style = ImGui::GetStyle();
        style.FontSizeBase = 19;
        style.WindowPadding = {28, 24};
        style.FramePadding = {14, 8};
        style.CellPadding = {6, 4};
        style.ItemSpacing = {12, 8};
        terra_menu::style();
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);
        ImGui_ImplSDLRenderer3_Init(renderer);
#ifdef _WIN32
        LauncherDpi launcher_dpi(window, renderer);
#endif
        {
            const auto logo = terra_launcher::load_logo(renderer);
            Wizard wizard(window, paths);
            wizard.enhanced_font = enhanced_font;
            wizard.pending_watch_id = watch_id;
            // Bound the hidden startup wait. Slow or offline checks continue after opening.
            const auto deadline = SDL_GetTicks() + 2500;
            while (wizard.update.startup_pending() && SDL_GetTicks() < deadline) {
                wizard.update.poll();
                SDL_PumpEvents();
                SDL_Delay(15);
            }
            bool startup_update = wizard.update.state == LauncherUpdate::State::Available && wizard.update.package;
            wizard.show_launcher();
            SDL_JoystickID settling_pad = 0;
            SDL_GamepadButton settling_button = SDL_GAMEPAD_BUTTON_INVALID;
            while (!wizard.quit_requested) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
#ifdef _WIN32
                    launcher_dpi.refresh();
                    launcher_dpi.event(&event);
#endif
                    const bool capturing_binding =
                        wizard.capturing_control() &&
                        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                    const bool closing = event.type == SDL_EVENT_QUIT ||
                        event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                    // Once the helper is staging, let it own the old launcher exit.
                    // Closing here could race with its ready marker and scratch cleanup.
                    if ((!closing && !startup_update) ||
                        (closing && wizard.update.state != LauncherUpdate::State::Installing))
                        wizard.handle_event(event);
                    if (capturing_binding && !wizard.capturing_control() && event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                        settling_pad = event.gbutton.which;
                        settling_button = SDL_GamepadButton(event.gbutton.button);
                    }
                    if (!capturing_binding)
                        ImGui_ImplSDL3_ProcessEvent(&event);
                }
                wizard.update.poll();
                if (wizard.update.state == LauncherUpdate::State::Restart) {
                    upgraded = true;
                    break;
                }
                if (!startup_update) {
                    wizard.poll_scores();
                    if (wizard.poll_running_game()) {
                        SDL_Delay(80);
                        continue;
                    }
                    if (!wizard.update.busy()) wizard.poll_import();
                }
                const auto navigation = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
                if (settling_pad) {
                    auto* pad = SDL_GetGamepadFromID(settling_pad);
                    if (!pad || !SDL_GetGamepadButton(pad, settling_button)) settling_pad = 0;
                }
                if (wizard.capturing_control() || settling_pad) io.ConfigFlags &= ~navigation;
                else io.ConfigFlags |= navigation;
                ImGui_ImplSDLRenderer3_NewFrame();
                ImGui_ImplSDL3_NewFrame();
#ifdef _WIN32
                launcher_dpi.refresh();
                launcher_dpi.frame(io);
#endif
                ImGui::NewFrame();
                if (startup_update) {
                    using Action = Wizard::StartupUpdateAction;
                    switch (wizard.draw_startup_update()) {
                    case Action::Later: startup_update = false; break;
                    case Action::Install:
                        // Keep the old main launcher hidden while this startup offer
                        // downloads, stages, or displays a recoverable error.
                        wizard.update.upgrade();
                        break;
                    case Action::ReadNotes: wizard.open_update_notes(); break;
                    case Action::Wait: break;
                    }
                } else wizard.draw(logo.get());
                ImGui::Render();
                SDL_SetRenderDrawColor(renderer, 20, 27, 32, 255);
                SDL_RenderClear(renderer);
                ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
                SDL_RenderPresent(renderer);
                SDL_Delay(10);
            }
        }
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
#ifndef _WIN32
        if (upgraded) {
#ifdef __APPLE__
            auto executable = paths.engine.parent_path() / "TerraDiverSetup";
#else
            auto executable = paths.engine.parent_path().parent_path() / terra_game_title;
#endif
            execl(executable.c_str(), executable.c_str(), static_cast<char*>(nullptr));
            throw std::runtime_error("Update installed. Open Terra Diver Enhanced Edition to play.");
        }
#endif
        return 0;
    } catch (const std::exception &e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, terra_game_title, e.what(), nullptr);
        SDL_Quit();
        return 1;
    }
}
