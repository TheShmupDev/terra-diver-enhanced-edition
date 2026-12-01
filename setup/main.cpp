#include "wizard.h"
#include "../src/desktop/playstation.h"
#include "wizard_widgets.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL_main.h>
#include <stdexcept>

using namespace setup;

int main(int argc, char **argv) {
    try {
        if (argc == 2 && std::string(argv[1]) == "--play-special") {
            const auto paths = setup_paths();
            const auto library = paths.home / "playstation";
            if (Preferences(paths.home / "settings.ini").get("collection", "playstation", "false") != "true" ||
                !disc::installed(library / "disc", disc::Version::PlayStation)) return 2;
            fs::copy_file(paths.ps_package / "game.toml", library / "game.toml", fs::copy_options::update_existing);
            return terra_play_special(library, {argv[0]}, paths.ps_package);
        }
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
            throw std::runtime_error(
                "The setup window could not open. Check that your display is connected.");
        auto paths = setup_paths();
        SDL_Window *window = SDL_CreateWindow("Terra Diver — Playtest setup", 760, 610,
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
            io.Fonts->AddFontFromFileTTF(paths.font.u8string().c_str(), 17);
        auto &style = ImGui::GetStyle();
        style.FontSizeBase = 17;
        style.WindowPadding = {28, 22};
        style.FramePadding = {10, 6};
        style.ItemSpacing = {10, 9};
        style.FrameRounding = 5;
        style.Colors[ImGuiCol_WindowBg] = {.075f, .105f, .13f, 1};
        style.Colors[ImGuiCol_FrameBg] = {.15f, .21f, .25f, 1};
        style.Colors[ImGuiCol_Button] = {.18f, .27f, .31f, 1};
        style.Colors[ImGuiCol_ButtonHovered] = {.25f, .40f, .43f, 1};
        style.Colors[ImGuiCol_ButtonActive] = {.18f, .48f, .40f, 1};
        style.Colors[ImGuiCol_CheckMark] = mint;
        style.Colors[ImGuiCol_SliderGrab] = mint;
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
        {
            Wizard wizard(window, paths);
            while (!wizard.quit_requested) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    const bool capturing_binding =
                        wizard.binding_index >= 0 &&
                        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                    wizard.handle_event(event);
                    if (!capturing_binding)
                        ImGui_ImplSDL3_ProcessEvent(&event);
                }
                if (wizard.poll_running_game()) {
                    SDL_Delay(80);
                    continue;
                }
                wizard.poll_import();
                ImGui_ImplSDLRenderer3_NewFrame();
                ImGui_ImplSDL3_NewFrame();
                ImGui::NewFrame();
                wizard.draw();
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
        return 0;
    } catch (const std::exception &e) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Terra Diver setup", e.what(), nullptr);
        SDL_Quit();
        return 1;
    }
}
