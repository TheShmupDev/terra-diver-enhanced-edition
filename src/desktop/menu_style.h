#pragma once
#include "pause_theme.h"
#include "app_identity.h"
#include "menu_favicon.h"
#include "imgui.h"
#include <algorithm>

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

// Keep the setting and all its choices together. On narrow windows the
// choices move below the label and wrap at option boundaries.
template<class Label>
inline bool option_row(const char* label, int& selected, int count, Label name, const char* help = nullptr,
                       const bool* enabled = nullptr, const char* unavailable = nullptr) {
    const auto& style = ImGui::GetStyle();
    const float spacing = style.ItemSpacing.x;
    const float radio = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x;
    const float left = ImGui::GetCursorScreenPos().x;
    const float width = ImGui::GetContentRegionAvail().x;
    const float label_width = std::max(164.f, ImGui::CalcTextSize(label).x + spacing);
    float choices_width = 0;
    for (int i = 0; i < count; ++i)
        choices_width += radio + ImGui::CalcTextSize(name(i)).x + (i ? spacing : 0);

    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (help && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", help);
    if (label_width + choices_width <= width) {
        ImGui::SameLine();
        ImGui::SetCursorScreenPos({left + label_width, ImGui::GetCursorScreenPos().y});
    }
    bool changed = false;
    for (int i = 0; i < count; ++i) {
        const char* text = name(i);
        if (i && ImGui::GetItemRectMax().x + spacing + radio + ImGui::CalcTextSize(text).x <= left + width)
            ImGui::SameLine();
        ImGui::PushID(i);
        const bool allowed = !enabled || enabled[i];
        if (!allowed) ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, .54f);
        ImGui::BeginDisabled(!allowed);
        if (ImGui::RadioButton(text, selected == i) && selected != i) {
            selected = i;
            changed = true;
        }
        const char* tip = allowed ? help : unavailable;
        if (tip && (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled) ||
                    ImGui::IsItemFocused()))
            ImGui::SetTooltip("%s", tip);
        ImGui::EndDisabled();
        if (!allowed) ImGui::PopStyleVar();
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}

template<size_t N>
inline bool option_row(const char* label, int& selected, const char* const (&names)[N], const char* help = nullptr,
                       const bool* enabled = nullptr, const char* unavailable = nullptr) {
    return option_row(label, selected, int(N), [&](int i) { return names[i]; }, help, enabled, unavailable);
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
