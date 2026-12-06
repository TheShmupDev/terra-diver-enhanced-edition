#include "wizard.h"
#include "../src/desktop/launcher_menu.h"
#include "inter_regular.h"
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
        SDL_Window *window = SDL_CreateWindow(terra_game_title, 840, 660,
                                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window)
            throw std::runtime_error("The setup window could not open.");
        SDL_SetWindowMinimumSize(window, 560, 470);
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
        {
            const auto logo = terra_launcher::load_logo(renderer);
            Wizard wizard(window, paths);
            wizard.enhanced_font = enhanced_font;
            wizard.pending_watch_id = watch_id;
            SDL_JoystickID settling_pad = 0;
            SDL_GamepadButton settling_button = SDL_GAMEPAD_BUTTON_INVALID;
            while (!wizard.quit_requested) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    const bool capturing_binding =
                        wizard.capturing_control() &&
                        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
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
                wizard.poll_scores();
                if (wizard.poll_running_game()) {
                    // Start the next download during play. Present the final result on return.
                    if (wizard.more_downloads_queued()) wizard.poll_import();
                    SDL_Delay(80);
                    continue;
                }
                if (!wizard.update.busy()) wizard.poll_import();
                const auto navigation = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
                if (settling_pad) {
                    auto* pad = SDL_GetGamepadFromID(settling_pad);
                    if (!pad || !SDL_GetGamepadButton(pad, settling_button)) settling_pad = 0;
                }
                if (wizard.capturing_control() || settling_pad) io.ConfigFlags &= ~navigation;
                else io.ConfigFlags |= navigation;
                ImGui_ImplSDLRenderer3_NewFrame();
                ImGui_ImplSDL3_NewFrame();
                ImGui::NewFrame();
                wizard.draw(logo.get());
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
