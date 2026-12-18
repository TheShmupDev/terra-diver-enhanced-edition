#pragma once
#include "menu_style.h"
#include "terra_logo_bmp.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace terra_launcher {
using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

struct Logo {
    Texture standard, high_density;

    SDL_Texture* get() const {
        // Read the current scale each frame so moving between monitors works.
        if (!standard || (high_density && ImGui::GetIO().DisplayFramebufferScale.y >= 1.5f))
            return high_density.get();
        return standard.get();
    }

    void reset() {
        standard.reset();
        high_density.reset();
    }
};

template<size_t N>
inline Texture logo_texture(SDL_Renderer* renderer, const unsigned char (&bytes)[N]) {
    auto* surface = SDL_LoadBMP_IO(SDL_IOFromConstMem(bytes, N), true);
    Texture logo(nullptr, SDL_DestroyTexture);
    if (surface) {
        logo.reset(SDL_CreateTextureFromSurface(renderer, surface));
        SDL_DestroySurface(surface);
    }
    return logo;
}

inline Logo load_logo(SDL_Renderer* renderer) {
    return {logo_texture(renderer, terra_logo_1x), logo_texture(renderer, terra_logo_2x)};
}

inline void radar(ImDrawList* draw, ImVec2 center, float radius) {
    const auto grid = IM_COL32(83, 124, 160, 95);
    for (int ring = 1; ring <= 3; ++ring)
        draw->AddCircle(center, radius * ring / 3, grid, 64);
    draw->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, grid);
    draw->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, grid);
    const float angle = float(std::fmod(ImGui::GetTime(), 9.0) * (6.2831853 / 9.0));
    draw->AddLine(center, {center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)},
                  IM_COL32(120, 184, 215, 175), 1.5f);
    for (ImVec2 blip : {ImVec2{-.34f, .24f}, ImVec2{.26f, -.37f}, ImVec2{.48f, -.21f}}) {
        ImVec2 p{center.x + radius * blip.x, center.y + radius * blip.y};
        draw->AddRectFilled({p.x - 2, p.y - 2}, {p.x + 2, p.y + 2}, IM_COL32(255, 186, 85, 220));
    }
}

inline bool banner(SDL_Texture* logo, ImFont* title_font, const char* title, bool show_exit = false,
                   const char* website = nullptr, const char* exit_label = "Exit",
                   const char* website_label = "Official website", float preferred_height = 104.f,
                   float reserved_right = 0.f) {
    const auto p = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = ImGui::GetMainViewport()->WorkSize.y < 520 ? 66.f : preferred_height;
    const ImVec2 end{p.x + width, p.y + height};
    auto* draw = ImGui::GetWindowDrawList();
    const auto left = IM_COL32(30, 41, 73, 255), right = IM_COL32(15, 30, 48, 255);
    draw->AddRectFilledMultiColor(p, end, left, right, right, left);
    draw->PushClipRect(p, end, true);

    const float logo_height = height - 14;
    const float logo_width = logo ? logo_height * logo->w / logo->h : 0.f;
    const float label_x = p.x + 16 + (logo ? logo_width + 16 : 0);
    const float font_size = height < 80 ? 19.f : 26.f;
    const char* edition = logo ? "" : "TERRA DIVER ENHANCED EDITION";
    const float label_width = std::max(title_font->CalcTextSizeA(font_size, FLT_MAX, 0, title).x,
                                      title_font->CalcTextSizeA(13, FLT_MAX, 0, edition).x);
    const float radar_right = end.x - (show_exit ? 100.f : 14.f);
    const float radius = std::min(height * .68f, (radar_right - label_x - label_width - 20) / 2);
    if (reserved_right <= 0.f && radius >= 24)
        radar(draw, {radar_right - radius, p.y + height * .55f}, radius);

    if (logo)
        draw->AddImage((ImTextureID)(intptr_t)logo, {p.x + 16, p.y + 7}, {label_x - 16, end.y - 7});
    const float fallback_height = logo ? 0.f : 16.f;
    const float link_height = website ? ImGui::GetTextLineHeight() + 4.f : 0.f;
    const float text_y = p.y + (height - fallback_height - font_size - link_height) / 2;
    draw->PushClipRect(p, {end.x - reserved_right, end.y}, true);
    if (!logo)
        draw->AddText(title_font, 13, {label_x, text_y}, IM_COL32(255, 195, 90, 255), edition);
    draw->AddText(title_font, font_size, {label_x, text_y + fallback_height}, ImGui::GetColorU32(ImGuiCol_Text), title);
    draw->PopClipRect();
    draw->AddLine({p.x, end.y - 1}, {end.x, end.y - 1}, IM_COL32(59, 80, 110, 255), 2);
    draw->AddLine({p.x, end.y - 1}, {label_x - 16, end.y - 1}, IM_COL32(255, 166, 65, 255), 2);
    draw->PopClipRect();

    ImGui::Dummy({width, height});
    const auto next = ImGui::GetCursorScreenPos();
    if (website) {
        ImGui::SetCursorScreenPos({label_x, text_y + fallback_height + font_size + 4.f});
        ImGui::TextLinkOpenURL(website_label, website);
        ImGui::SetCursorScreenPos(next);
    }
    if (!show_exit) return false;
    ImGui::SetCursorScreenPos({end.x - 82, p.y + (height - 34) / 2});
    const bool exit = ImGui::Button(exit_label, {68, 34});
    ImGui::SetCursorScreenPos(next);
    return exit;
}

inline bool play_button(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(106, 221, 167, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(145, 240, 192, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(79, 186, 143, 255));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(11, 34, 31, 255));
    const bool click = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return click;
}

// Keep the whole row a standard button so keyboard and gamepad activation share the mouse target.
inline bool action(const char* label, bool primary, float height, bool verified = false, float width = -1.f) {
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0, .5f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {28, 8});
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(47, 62, 105, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(60, 77, 126, 255));
    }
    const bool chosen = ImGui::Button(label, {width, height});
    if (primary) ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    const auto p = ImGui::GetItemRectMin(), end = ImGui::GetItemRectMax();
    const bool active = ImGui::IsItemFocused() || ImGui::IsItemHovered();
    const auto ink = ImGui::GetColorU32(terra_menu::color(active || primary ? pause_theme::gold : pause_theme::line));
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled({p.x + 6, p.y + 8}, {p.x + 9, end.y - 8}, ink);
    const float x = end.x - (active ? 18 : 22), y = (p.y + end.y) * .5f;
    const ImVec2 arrow[] = {{x - 5, y - 5}, {x, y}, {x - 5, y + 5}};
    draw->AddPolyline(arrow, 3, ink, 2.f);
    if (verified) {
        const float check = end.x - 45;
        const ImVec2 tick[] = {{check - 6, y}, {check - 1, y + 5}, {check + 7, y - 5}};
        draw->AddPolyline(tick, 3, IM_COL32(106, 221, 167, 255), 2.5f);
    }
    return chosen;
}
} // namespace terra_launcher
