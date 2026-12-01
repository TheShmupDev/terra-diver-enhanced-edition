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
#include "../desktop/collection.h"
#include "../desktop/collection_content.h"

namespace terra_edition {
struct Edition { const char* id; const char* name; };
inline constexpr Edition saturn{"saturn", "Sega Saturn"}, stv{"stv", "ST-V Arcade"};
inline constexpr Edition desktop[] = {saturn, stv};
inline constexpr Edition stv_oubu{"stv-oubu", "ST-V Arcade with Ōbu"};
inline constexpr Edition saturn_oubu{"saturn-oubu", "Saturn with Ōbu"};
inline constexpr Edition stv_music{"stv-music", "ST-V Arcade with PlayStation music"};
inline constexpr Edition stv_oubu_music{"stv-oubu-music", "ST-V Arcade with Ōbu and PlayStation music"};
inline constexpr Edition stv_ps_rules{"stv-ps-rules", "ST-V with Ōbu, PlayStation music and rank"};
inline constexpr Edition media{"media", "Music & movies"}, saturn_audio{"media", "Saturn disc audio"};
inline constexpr Edition source[] = {saturn, saturn_oubu, {"playstation", "PlayStation Special Mode"},
                                     stv, stv_oubu, stv_music, stv_oubu_music, stv_ps_rules, media};

inline std::vector<Edition> packaged(const std::filesystem::path& assets, bool playstation = true) {
    std::vector<Edition> choices{saturn};
    if (playstation && std::filesystem::is_regular_file(assets / "saturn-oubu/game.cue")) choices.push_back(saturn_oubu);
    if (playstation && std::filesystem::is_regular_file(assets / "playstation/runtime-id.txt") &&
        std::filesystem::is_regular_file(assets / "playstation/disc/game.cue"))
        choices.push_back({"playstation", "PlayStation Special Mode"});
    choices.push_back(stv);
    const bool ship = playstation && std::filesystem::is_regular_file(assets / "stv/oubu-web.bin") &&
                      std::filesystem::is_regular_file(assets / "stv/oubu.bin");
    if (ship) choices.push_back(stv_oubu);
    if (playstation && std::filesystem::is_regular_file(assets / "stv/music/STG01.pcm")) {
        choices.push_back(stv_music);
        if (ship) {
            choices.push_back(stv_oubu_music);
            if (std::filesystem::is_regular_file(assets / "stv/special-rank.bin")) choices.push_back(stv_ps_rules);
        }
    }
    if (terra_has_media(assets / "collection", playstation)) choices.push_back(playstation ? media : saturn_audio);
    return choices;
}

// A selected index, -1 for cancel, or -2 if the window could not open.
inline int choose(const Edition* editions, int count, const char* heading = "Choose a version") {
    const auto subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMEPAD;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_Init(subsystems) ||
        !SDL_CreateWindowAndRenderer("Terra Diver", 480, 154 + count * 54,
                                     SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
        std::fprintf(stderr, "Could not open the edition chooser: %s\n", SDL_GetError());
        SDL_QuitSubSystem(subsystems);
        return -2;
    }

    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigNavCursorVisibleAlways = true;
    ImFontConfig font;
    font.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(inter_regular), sizeof(inter_regular), 18, &font);
    auto& style = ImGui::GetStyle();
    style.FontSizeBase = 18;
    style.WindowPadding = {26, 18};
    style.ItemSpacing = {8, 10};
    style.FramePadding = {16, 8};
    style.FrameRounding = 4;
    style.ButtonTextAlign = {0, .5f};
    style.Colors[ImGuiCol_WindowBg] = {.065f, .09f, .11f, 1};
    style.Colors[ImGuiCol_Button] = {.14f, .20f, .23f, 1};
    style.Colors[ImGuiCol_ButtonHovered] = {.20f, .31f, .34f, 1};
    style.Colors[ImGuiCol_ButtonActive] = {.18f, .40f, .36f, 1};
    style.Colors[ImGuiCol_NavCursor] = {.50f, .91f, .78f, 1};
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);

    int result = -1, focused = 0;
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
        ImGui::PushFont(nullptr, 24);
        ImGui::TextUnformatted(heading);
        ImGui::PopFont();
        for (int i = 0; i < count; ++i) {
            if (i == next) ImGui::SetKeyboardFocusHere();
            const bool chosen = ImGui::Button(editions[i].name, {-1, 44});
            if (i == 0) ImGui::SetItemDefaultFocus();
            if (ImGui::IsItemFocused()) focused = i;
            if (open && (chosen || (ImGui::IsItemFocused() && ImGui::IsKeyReleased(ImGuiKey_GamepadStart)))) {
                result = i;
                open = false;
            }
        }
        ImGui::Spacing();
        if (io.BackendFlags & ImGuiBackendFlags_HasGamepad) {
            ImGui::TextUnformatted("D-pad or left stick to choose");
            ImGui::TextUnformatted("Bottom face button or Start to play");
        } else {
            ImGui::TextUnformatted("Arrow keys to choose  ·  Enter to play");
        }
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
    return result;
}

inline int configure_content() {
    constexpr Edition options[] = {{"include", "Include PlayStation content"}, {"skip", "Skip PlayStation content"}};
    int choice = choose(options, 2, "PlayStation content");
    if (choice >= 0 && !terra_content::save(choice == 0)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Terra Diver", "Could not save the content setting.", nullptr);
        return -2;
    }
    return choice;
}

inline bool ps_edition(const Edition& edition) {
    const std::string_view id(edition.id);
    return id != "saturn" && id != "stv" && id != "media";
}

// Use the same opt-in and management flow for a prepared source checkout and a personal package.
template <class Choices>
int choose_content(Choices choices, bool ps_media, std::string& selected) {
    const auto all = choices(true);
    const auto sega = choices(false);
    const bool optional = std::any_of(all.begin(), all.end(), ps_edition) ||
        (ps_media && std::any_of(all.begin(), all.end(), [](auto& e) { return std::string_view(e.id) == "media"; }));
    auto enabled = terra_content::read();
    if (optional && !enabled) {
        const int result = configure_content();
        if (result < 0) return result;
        enabled = result == 0;
    }
    for (;;) {
        auto menu = enabled.value_or(false) ? all : sega;
        if (optional) menu.push_back({"manage", "Manage content"});
        if (menu.empty()) return -1;
        int n = choose(menu.data(), int(menu.size()));
        if (n < 0) return n;
        if (std::string_view(menu[n].id) != "manage") {
            selected = menu[n].id;
            return n;
        }
        const int change = configure_content();
        if (change == -2) return change;
        if (change >= 0) enabled = change == 0;
    }
}

inline int choose_source(int argc, char** argv) {
    std::string selection;
    const int result = choose_content([&](bool ps) {
        std::vector<Edition> choices;
        for (auto& entry : source) {
            if (!ps && ps_edition(entry)) continue;
            if (argc > 2 && !std::any_of(argv + 2, argv + argc, [&](const char* id) { return std::string_view(entry.id) == id; }))
                continue;
            if (std::string_view(entry.id) == "media" && !terra_has_media("private/variants/collection", ps)) continue;
            choices.push_back(!ps && std::string_view(entry.id) == "media" ? saturn_audio : entry);
        }
        return choices;
    }, terra_has_ps_media("private/variants/collection"), selection);
    if (result >= 0) std::puts(selection.c_str());
    return result == -2 ? 2 : 0;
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
