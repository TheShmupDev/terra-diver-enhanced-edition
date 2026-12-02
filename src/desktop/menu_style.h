#pragma once
#include "pause_theme.h"
#include "app_identity.h"
#include "menu_favicon.h"
#include "imgui.h"

namespace terra_menu {
inline ImVec4 color(SDL_FColor c) { return {c.r, c.g, c.b, c.a}; }

inline void style() {
    using namespace pause_theme;
    auto& s = ImGui::GetStyle();
    ImGui::GetIO().ConfigNavCursorVisibleAlways = true;
    s.DisabledAlpha = .78f;
    s.FrameRounding = s.GrabRounding = s.PopupRounding = 3;
    s.WindowBorderSize = s.ChildBorderSize = s.FrameBorderSize = 0;
    s.PopupBorderSize = 1;
    for (auto id : {ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg}) s.Colors[id] = color(panel);
    for (auto id : {ImGuiCol_FrameBg, ImGuiCol_Button, ImGuiCol_Header, ImGuiCol_TitleBgActive}) s.Colors[id] = color(field);
    for (auto id : {ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered, ImGuiCol_FrameBgHovered,
                    ImGuiCol_ButtonActive, ImGuiCol_HeaderActive, ImGuiCol_FrameBgActive}) s.Colors[id] = color(focus);
    for (auto id : {ImGuiCol_NavCursor, ImGuiCol_CheckMark, ImGuiCol_SliderGrab,
                    ImGuiCol_SliderGrabActive, ImGuiCol_PlotHistogram}) s.Colors[id] = color(gold);
    s.Colors[ImGuiCol_Text] = color(ink);
    s.Colors[ImGuiCol_TextDisabled] = color(muted);
    s.Colors[ImGuiCol_Border] = s.Colors[ImGuiCol_Separator] = color(line);
    s.Colors[ImGuiCol_TableHeaderBg] = color(header);
}

inline void heading(const char* title) {
    ImGui::PushFont(nullptr, 28);
    const float size = std::round(ImGui::GetTextLineHeight() * 32 / 28);
    const auto p = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    menu_favicon::draw(p.x, p.y, size, [draw](SDL_FRect r, SDL_Color c) {
        draw->AddRectFilled({r.x, r.y}, {r.x + r.w, r.y + r.h}, IM_COL32(c.r, c.g, c.b, c.a));
    });
    ImGui::Dummy({size, size});
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(title);
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
}
}
