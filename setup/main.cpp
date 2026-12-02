#include "wizard.h"
#include "../src/desktop/app_identity.h"
#include "../src/desktop/edition_font.h"
#include "wizard_widgets.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include <SDL3/SDL_main.h>
#include <stdexcept>

using namespace setup;

int main(int argc, char **argv) {
    try {
        if (argc > 1) return 2;
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
            throw std::runtime_error(
                "The setup window could not open. Check that your display is connected.");
        auto paths = setup_paths();
        SDL_Window *window = SDL_CreateWindow(terra_game_title, 680, 520,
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
        else
            io.Fonts->AddFontDefault();
        auto* enhanced_font = terra_edition_font();
        auto &style = ImGui::GetStyle();
        style.FontSizeBase = 17;
        style.WindowPadding = {28, 24};
        style.FramePadding = {14, 8};
        style.CellPadding = {6, 4};
        style.ItemSpacing = {12, 8};
        style.WindowBorderSize = style.ChildBorderSize = style.FrameBorderSize = style.PopupBorderSize = 0;
        style.FrameRounding = 12;
        style.PopupRounding = style.GrabRounding = style.ScrollbarRounding = 10;
        style.Colors[ImGuiCol_NavCursor] = mint;
        style.Colors[ImGuiCol_WindowBg] = {.075f, .09f, .10f, 1};
        style.Colors[ImGuiCol_FrameBg] = {.13f, .16f, .17f, 1};
        style.Colors[ImGuiCol_Button] = {.17f, .20f, .21f, 1};
        style.Colors[ImGuiCol_ButtonHovered] = {.25f, .40f, .43f, 1};
        style.Colors[ImGuiCol_ButtonActive] = {.18f, .48f, .40f, 1};
        style.Colors[ImGuiCol_FrameBgHovered] = style.Colors[ImGuiCol_ButtonHovered];
        style.Colors[ImGuiCol_FrameBgActive] = style.Colors[ImGuiCol_ButtonActive];
        style.Colors[ImGuiCol_Header] = style.Colors[ImGuiCol_Button];
        style.Colors[ImGuiCol_HeaderHovered] = style.Colors[ImGuiCol_ButtonHovered];
        style.Colors[ImGuiCol_HeaderActive] = style.Colors[ImGuiCol_ButtonActive];
        style.Colors[ImGuiCol_TableHeaderBg] = style.Colors[ImGuiCol_WindowBg];
        style.Colors[ImGuiCol_CheckMark] = mint;
        style.Colors[ImGuiCol_SliderGrab] = mint;
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
        {
            Wizard wizard(window, paths);
            wizard.enhanced_font = enhanced_font;
            while (!wizard.quit_requested) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    const bool capturing_binding =
                        wizard.capturing_control() &&
                        (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
                    wizard.handle_event(event);
                    if (!capturing_binding)
                        ImGui_ImplSDL3_ProcessEvent(&event);
                }
                wizard.poll_scores();
                if (wizard.poll_running_game()) {
                    SDL_Delay(80);
                    continue;
                }
                wizard.poll_import();
                const auto navigation = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
                if (wizard.capturing_control()) io.ConfigFlags &= ~navigation;
                else io.ConfigFlags |= navigation;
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
