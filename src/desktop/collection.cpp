#include "collection.h"
#include "collection_content.h"
#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "inter_regular.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
struct Item {
    std::string shelf, title;
    fs::path stem;
    int width, height;
    bool still;
};

std::vector<Item> catalog(const fs::path& folder, bool playstation = true) {
    std::ifstream in(folder / "index.tsv");
    std::vector<Item> items;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string shelf, title, stem;
        int w, h;
        if (!std::getline(fields, shelf, '\t') || !std::getline(fields, title, '\t') ||
            !std::getline(fields, stem, '\t') || !(fields >> w >> h) || shelf.empty() || title.empty() ||
            stem.empty() || stem.find("..") != std::string::npos || fs::u8path(stem).has_root_path() ||
            w < 0 || h < 0 || w > 1024 || h > 1024 || (w % 2) || (h % 2) || bool(w) != bool(h)) return {};
        std::string kind;
        fields >> kind;
        if (!kind.empty() && (kind != "still" || !w)) return {};
        if (!playstation && shelf != "Saturn disc audio") continue;
        items.push_back({shelf, title, folder / fs::u8path(stem), w, h, kind == "still"});
    }
    return items;
}

struct Player {
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> audio{nullptr, SDL_DestroyAudioStream};
    std::unique_ptr<Uint8, decltype(&SDL_free)> pcm{nullptr, SDL_free};
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture{nullptr, SDL_DestroyTexture};
    std::ifstream video;
    std::vector<Uint8> planes;
    int width = 0, height = 0, frames = 0, last = -1;
    Uint32 samples = 0, rate = 0;
    bool paused = false;

    bool start(const Item& item, SDL_Renderer* renderer) {
        width = item.width;
        height = item.height;
        if (item.still) {
            auto file = item.stem;
            file += ".bmp";
            const auto path = file.u8string();
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image{
                SDL_LoadBMP(reinterpret_cast<const char*>(path.c_str())), SDL_DestroySurface};
            if (!image || image->w != width || image->h != height) return SDL_SetError("Missing or incomplete artwork.");
            texture.reset(SDL_CreateTextureFromSurface(renderer, image.get()));
            return texture && SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
        }
        SDL_AudioSpec spec{};
        Uint8* data = nullptr;
        Uint32 bytes = 0;
        auto file = item.stem;
        file += ".wav";
        std::error_code ec;
        const auto size = fs::file_size(file, ec);
        if (ec || !size || size > 64 * 1024 * 1024)
            return SDL_SetError("Missing or oversized recording.");
        // SDL accepts UTF-8 paths on every host, including Windows.
        const auto path = file.u8string();
        if (!SDL_LoadWAV(reinterpret_cast<const char*>(path.c_str()), &spec, &data, &bytes)) return false;
        pcm.reset(data);
        if (spec.channels != 2 || spec.format != SDL_AUDIO_S16LE || spec.freq <= 0 || bytes == 0 || bytes % 4)
            return SDL_SetError("Invalid stereo recording.");
        samples = bytes / 4;
        rate = spec.freq;
        audio.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr));
        if (!audio) return false;
        if (width) {
            auto stream = item.stem;
            stream += ".yuv";
            video.open(stream, std::ios::binary | std::ios::ate);
            planes.resize(size_t(width) * height * 3 / 2);
            const std::streamoff size = video.tellg();
            if (size <= 0 || size % planes.size() || size / planes.size() > 20000)
                return SDL_SetError("Missing or incomplete movie frames.");
            frames = int(size / planes.size());
            if (std::abs(double(frames) / 15 - double(samples) / rate) > 0.1)
                return SDL_SetError("Movie and audio durations differ.");
            const SDL_PropertiesID props = SDL_CreateProperties();
            SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_IYUV);
            SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER, SDL_COLORSPACE_JPEG);
            SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STREAMING);
            SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width);
            SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height);
            texture.reset(SDL_CreateTextureWithProperties(renderer, props));
            SDL_DestroyProperties(props);
            if (!texture) return false;
            SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
        }
        return seek(0) && SDL_ResumeAudioStreamDevice(audio.get());
    }

    double duration() const { return double(samples) / rate; }
    double position() const {
        // Audio consumption is the presentation clock, including after a seek or pause.
        const auto remaining = std::max(0, SDL_GetAudioStreamQueued(audio.get()));
        return double(samples - std::min(samples, Uint32(remaining) / 4)) / rate;
    }
    bool seek(double seconds) {
        Uint32 pos = Uint32(std::clamp(seconds, 0., duration()) * rate);
        return SDL_ClearAudioStream(audio.get()) &&
               SDL_PutAudioStreamData(audio.get(), pcm.get() + size_t(pos) * 4, int(samples - pos) * 4) &&
               SDL_FlushAudioStream(audio.get());
    }
    bool toggle() {
        if (position() >= duration() && !seek(0)) return false;
        paused = !paused;
        return paused ? SDL_PauseAudioStreamDevice(audio.get()) : SDL_ResumeAudioStreamDevice(audio.get());
    }
    bool picture(double seconds) {
        if (!frames) return true;
        const int frame = std::min(int(seconds * 15), frames - 1);
        if (frame == last) return true;
        if (frame != last + 1 || last < 0) video.seekg(std::streamoff(frame) * planes.size());
        if (!video.read(reinterpret_cast<char*>(planes.data()), planes.size())) return SDL_SetError("Movie read failed.");
        const int y = width * height;
        if (!SDL_UpdateYUVTexture(texture.get(), nullptr, planes.data(), width, planes.data() + y, width / 2,
                                  planes.data() + y + y / 4, width / 2)) return false;
        last = frame;
        return true;
    }
};

std::string stamp(double seconds) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "%d:%02d", int(seconds) / 60, int(seconds) % 60);
    return buf;
}
}

bool terra_has_ps_media(const std::filesystem::path& folder) {
    const auto items = catalog(folder);
    return std::any_of(items.begin(), items.end(), [](const auto& item) { return item.shelf.starts_with("PlayStation "); });
}

bool terra_has_media(const std::filesystem::path& folder, bool playstation) {
    return !catalog(folder, playstation).empty();
}

int terra_media_library(const std::filesystem::path& folder) {
    const auto items = catalog(folder, terra_content::read().value_or(true));
    if (items.empty()) {
        std::fprintf(stderr, "Could not open the media library. Run port.py prepare-media.\n");
        return 2;
    }
    std::vector<std::string> shelves;
    for (const auto& item : items)
        if (std::find(shelves.begin(), shelves.end(), item.shelf) == shelves.end()) shelves.push_back(item.shelf);
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    const auto flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD;
    const char* title = shelves.size() == 1 && shelves[0] == "Saturn disc audio" ? "Terra Diver · Saturn disc audio" : "Terra Diver · Music & movies";
    if (!SDL_Init(flags) || !SDL_CreateWindowAndRenderer(title, 900, 540,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
        std::fprintf(stderr, "Media library: %s\n", SDL_GetError());
        SDL_QuitSubSystem(flags);
        return 2;
    }
    SDL_SetWindowMinimumSize(window, 560, 360);
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigNavCursorVisibleAlways = true;
    ImFontConfig font;
    font.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(inter_regular), sizeof(inter_regular), 18, &font);
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {18, 16};
    style.ItemSpacing = {8, 8};
    style.FramePadding = {8, 6};
    style.FrameRounding = 4;
    style.Colors[ImGuiCol_WindowBg] = {.065f, .09f, .11f, 1};
    style.Colors[ImGuiCol_NavCursor] = {.50f, .91f, .78f, 1};
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);
    std::string error;
    std::unique_ptr<Player> player;
    size_t shelf = 0;
    const Item* selected = nullptr;
    for (bool open = true; open;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) open = false;
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        if ((ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) open = false;
        const auto* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("Music & movies", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        ImGui::SetNextItemWidth(-1);
        if (shelves.size() == 1) ImGui::TextUnformatted(shelves.front().c_str());
        else if (ImGui::BeginCombo("##Shelf", shelves[shelf].c_str())) {
            for (size_t i = 0; i < shelves.size(); ++i) {
                if (ImGui::Selectable(shelves[i].c_str(), shelf == i)) shelf = i;
                if (i == shelf) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::BeginChild("Tracks", {std::clamp(vp->WorkSize.x * .28f, 145.f, 280.f), 0}, ImGuiChildFlags_Borders);
        for (const auto& item : items) {
            if (item.shelf != shelves[shelf]) continue;
            if (ImGui::Selectable(item.title.c_str(), selected == &item)) {
                selected = &item;
                player = std::make_unique<Player>();
                error.clear();
                if (!player->start(item, renderer)) { error = SDL_GetError(); player.reset(); }
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Playback");
        ImGui::TextUnformatted(selected ? selected->title.c_str() : "Choose a recording");
        if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
        if (player && !error.empty()) player.reset();
        if (player) {
            auto& p = *player;
            auto pos = p.audio ? p.position() : 0.;
            if (!p.picture(pos)) { error = SDL_GetError(); }
            if (p.texture) {
                auto space = ImGui::GetContentRegionAvail();
                float scale = std::max(.1f, std::min(space.x / p.width, (space.y - (p.audio ? 108.f : 0.f)) / p.height));
                ImGui::Image((ImTextureID)(intptr_t)p.texture.get(), {p.width * scale, p.height * scale});
            }
        }
        if (player && player->audio) {
            auto& p = *player;
            auto pos = p.position();
            float value = float(pos);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderFloat("##Seek", &value, 0.f, float(p.duration()), "", ImGuiSliderFlags_AlwaysClamp) &&
                !p.seek(value)) error = SDL_GetError();
            ImGui::Text("%s / %s", stamp(pos).c_str(), stamp(p.duration()).c_str());
            const bool ended = pos >= p.duration();
            if (ImGui::Button(ended ? "Replay" : p.paused ? "Resume" : "Pause") ||
                ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false)) {
                if (ended) p.paused = true;
                if (!p.toggle()) error = SDL_GetError();
            }
        }
        ImGui::EndChild();
        ImGui::End();
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 16, 23, 28, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
        SDL_Delay(10);
    }
    player.reset();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(flags);
    return 0;
}
