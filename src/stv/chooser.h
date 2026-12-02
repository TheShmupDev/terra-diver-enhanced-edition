#pragma once

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "inter_regular.h"
#include "../desktop/app_identity.h"
#include "../desktop/edition_font.h"
#include "../desktop/collection.h"


namespace terra_edition {
struct Edition {
    const char* id;
    const char* name;
};
inline constexpr Edition saturn{"saturn", "Sega Saturn"};
inline constexpr Edition stv{"stv", "ST-V Arcade"};
inline constexpr Edition enhanced{"enhanced", "Enhanced Edition"};
inline constexpr Edition media{"media", "Saturn disc audio"};

inline constexpr Edition games[] = {enhanced, stv, saturn};

inline std::vector<Edition> packaged(const std::filesystem::path& assets) {
    auto has = [&](const char* file) { return std::filesystem::is_regular_file(assets / file); };
    std::vector<Edition> choices(std::begin(games), std::end(games));
    if (!has("stv/cartridge.bin")) choices = {saturn};
    if (terra_has_media(assets / "collection")) choices.push_back(media);
    return choices;
}

// Closing the chooser leaves selection empty. A nonzero status means the UI could not open.
inline int choose(const std::vector<Edition>& editions, std::string_view& selection) {
    selection = {};
    const int count = static_cast<int>(editions.size());
    if (!count) return 0;
    const auto subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMEPAD;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_Init(subsystems) ||
        !SDL_CreateWindowAndRenderer(terra_game_title, 448, 128 + count * 58,
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
        std::fprintf(stderr, "Could not open the edition chooser: %s\n", SDL_GetError());
        SDL_QuitSubSystem(subsystems);
        return 2;
    }

    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigNavCursorVisibleAlways = true;
    ImFontConfig font;
    font.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(inter_regular), sizeof(inter_regular), 18, &font);
    auto* enhanced_font = terra_edition_font();
    auto& style = ImGui::GetStyle();
    style.FontSizeBase = 18;
    style.WindowPadding = {28, 24};
    style.ItemSpacing = {12, 10};
    style.FramePadding = {16, 8};
    style.FrameRounding = 6;
    style.ButtonTextAlign = {0, .5f};
    style.Colors[ImGuiCol_WindowBg] = {.065f, .09f, .11f, 1};
    style.Colors[ImGuiCol_Button] = {.14f, .20f, .23f, 1};
    style.Colors[ImGuiCol_ButtonHovered] = {.20f, .31f, .34f, 1};
    style.Colors[ImGuiCol_ButtonActive] = {.18f, .40f, .36f, 1};
    style.Colors[ImGuiCol_NavCursor] = {.50f, .91f, .78f, 1};
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);

    int focused = 0;
    for (bool open = true; open;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) open = false;
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
        if (!open) break;
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadBack)) open = false;
        const int stick = int(ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown, false)) -
                          int(ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp, false));
        const int next = stick ? std::clamp(focused + stick, 0, count - 1) : -1;
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("Editions", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        ImGui::PushFont(nullptr, 28);
        ImGui::TextUnformatted("Terra Diver");
        ImGui::PopFont();
        for (int i = 0; i < count; ++i) {
            if (i == next) ImGui::SetKeyboardFocusHere();
            const bool music = std::string_view(editions[i].id) == media.id;
            const std::string label = music ? "Saturn disc audio" : std::string("Play ") + editions[i].name;
            const bool featured = std::string_view(editions[i].id) == enhanced.id;
            if (featured) ImGui::PushFont(enhanced_font, 20);
            const bool chosen = ImGui::Button(label.c_str(), {-1, 48});
            if (featured) ImGui::PopFont();
            if (i == 0) ImGui::SetItemDefaultFocus();
            if (ImGui::IsItemFocused()) focused = i;
            if (open && (chosen || (ImGui::IsItemFocused() && ImGui::IsKeyReleased(ImGuiKey_GamepadStart)))) {
                selection = editions[i].id;
                open = false;
            }
        }
        ImGui::Spacing();
        ImGui::TextDisabled("%s", (io.BackendFlags & ImGuiBackendFlags_HasGamepad)
            ? "D-pad to choose. Start to play." : "Arrow keys to choose. Enter to play.");
        ImGui::End();
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 16, 23, 28, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(8);
    }
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(subsystems);
    return 0;
}

inline int choose_source(int argc, char** argv) {
    auto requested = [&](const char* id) {
        return argc <= 2 || std::find(argv + 2, argv + argc, std::string_view(id)) != argv + argc;
    };
    std::vector<Edition> choices;
    for (const auto& game : games) {
        if (requested(game.id)) choices.push_back(game);
    }
    if (requested(media.id) && terra_has_media("private/variants/collection")) choices.push_back(media);
    std::string_view selection;
    const int status = choose(choices, selection);
    if (!selection.empty()) std::puts(selection.data());
    return status;
}

inline int arcade(const std::filesystem::path& folder, const std::vector<char*>& args, bool graphical) {
    namespace fs = std::filesystem;
#ifdef _WIN32
    constexpr auto name = "TerraDiverSTV.exe";
#else
    constexpr auto name = "TerraDiverSTV";
#endif
    fs::path program = folder / name;
    if (!fs::is_regular_file(program)) program = folder.parent_path() / "stv" / name;
    if (!fs::is_regular_file(program)) {
        const char* message = "Import the arcade cartridge and BIOS with port.py prepare-stv and select ST-V again.";
        std::fprintf(stderr, "%s\n", message);
        if (graphical) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Terra Diver", message, nullptr);
        return 2;
    }
    auto path8 = program.u8string();
    std::string path(path8.begin(), path8.end());
    std::vector<const char*> options{path.c_str()};
    options.insert(options.end(), args.begin() + 1, args.end());
    options.push_back(nullptr);
    SDL_Process* game = SDL_CreateProcess(options.data(), false);
    if (!game) { std::fprintf(stderr, "%s\n", SDL_GetError()); return 2; }
    int status = 2;
    SDL_WaitProcess(game, true, &status);
    SDL_DestroyProcess(game);
    return status;
}
}
