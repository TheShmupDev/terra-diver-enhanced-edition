#pragma once
#include "wizard.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace setup::menu {
inline constexpr auto& blue = score_notice::hud_ink;
inline constexpr auto& gold = score_notice::warm;
inline ImU32 color(uint32_t rgb) {
    return IM_COL32((rgb>>16)&255, (rgb>>8)&255, rgb&255, 255);
}

// Keep the import wizard's original style outside the installed launcher.
struct Style {
    int colors = 0;
    const bool active;
    explicit Style(bool enabled = true) : active(enabled) {
        if (!active) return;
        auto set = [&](ImGuiCol id, uint32_t rgb) {
            ImGui::PushStyleColor(id, color(rgb));
            ++colors;
        };
        for (auto id : {ImGuiCol_WindowBg, ImGuiCol_ChildBg, ImGuiCol_PopupBg}) set(id, blue[2]);
        for (auto id : {ImGuiCol_Button, ImGuiCol_FrameBg, ImGuiCol_TableHeaderBg}) set(id, blue[3]);
        for (auto id : {ImGuiCol_Header, ImGuiCol_Border, ImGuiCol_Separator}) set(id, blue[5]);
        for (auto id : {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_HeaderHovered,
                        ImGuiCol_FrameBgActive, ImGuiCol_ButtonActive, ImGuiCol_HeaderActive}) set(id, 0x003488);
        for (auto id : {ImGuiCol_NavCursor, ImGuiCol_CheckMark, ImGuiCol_PlotHistogram,
                        ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive}) set(id, gold[2]);
        set(ImGuiCol_Text, blue[11]);
        set(ImGuiCol_TextLink, blue[9]);
        for (auto id : {ImGuiStyleVar_FrameRounding, ImGuiStyleVar_GrabRounding, ImGuiStyleVar_PopupRounding})
            ImGui::PushStyleVar(id, 0.f);
    }
    Style(const Style&) = delete;
    Style& operator=(const Style&) = delete;
    ~Style() {
        if (!active) return;
        ImGui::PopStyleColor(colors);
        ImGui::PopStyleVar(3);
    }
};

inline void frame(float inset) {
    auto* draw = ImGui::GetWindowDrawList();
    const auto p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    const ImVec2 a{p.x+inset, p.y+inset}, b{p.x+s.x-inset, p.y+s.y-inset};
    draw->AddRect(a, b, color(blue[5]), 0.f, 2.f);
    for (float x : {a.x, b.x-24}) for (float y : {a.y, b.y-2})
        draw->AddRectFilled({x,y}, {x+24,y+2}, color(blue[8]));
}

// Keep native ImGui controls for layout, navigation, tooltips and accessibility.
// Their visible legends use the same 8x8 tiles, palette and rotation as Pause.
struct Art {
    const Wizard& view;

    void legend(ImVec2 a, ImVec2 b, std::string_view label, int scale, bool warm,
                bool center = true, bool cursor = false) const {
        auto* draw = ImGui::GetWindowDrawList();
        label = label.substr(0, label.find("##"));
        const float width = b.x-a.x, mid = (a.y+b.y)*.5f;
        const int span = score_notice::text_width(label);
        const bool ascii = std::all_of(label.begin(), label.end(), [](unsigned char c) { return c >= 32 && c < 127; });
        if (ascii) while (scale > 2 && span*scale > width) --scale;
        auto ship_offset = [&](float text_width) {
            if (!cursor || !view.menu_ship || width < text_width + 14*scale) return 0.f;
            const float offset = 6.f*scale;
            const float right = std::floor(a.x+(width-text_width)*.5f+offset)-5*scale;
            const float top = std::floor(mid)-4*scale;
            menu_tiles::draw_tile(view.menu_ship->data(), 8, true, [&](int x, int y, uint32_t rgb) {
                const float px = right-y*scale, py = top+x*scale;
                draw->AddRectFilled({px,py}, {px+scale,py+scale}, ImGui::GetColorU32(color(rgb)));
            });
            return offset;
        };
        if (!ascii || span*scale > width) {
            // The original alphabet has no kana. Use the bundled Japanese face
            // for these labels, keeping the same emphasis and button bounds.
            auto* font = ImGui::GetFont();
            float height = scale >= 3 ? 34.f : 21.f;
            const auto* end = label.data()+label.size();
            auto measure = [&] { return font->CalcTextSizeA(height, FLT_MAX, 0, label.data(), end); };
            if (measure().x > width) height *= width / measure().x;
            const float text_width = measure().x;
            ImVec2 pos{std::floor(a.x+(center ? (width-text_width)*.5f+ship_offset(text_width) : 0.f)),
                       std::floor(mid-height*.5f)};
            const auto ink = ImGui::GetColorU32(color(warm ? gold[3] : blue[11]));
            draw->AddText(font, height, pos, ink, label.data(), end);
            if (warm) draw->AddText(font, height, {pos.x+1,pos.y}, ink, label.data(), end);
            return;
        }
        float left = std::floor(a.x+(center ? (width-span*scale)*.5f+ship_offset(span*scale) : 0.f));
        const float top = std::floor(mid)-4*scale;
        auto pixel = [&](int x, int y, uint32_t rgb) {
            const float px = left+x*scale, py = top+y*scale;
            draw->AddRectFilled({px,py}, {px+scale,py+scale}, ImGui::GetColorU32(color(rgb)));
        };
        const auto& font = view.score_font ? *view.score_font : menu_tiles::startup_font();
        for (char c : label) {
            if (c != ' ') menu_tiles::draw_tile(font.data()+(c-' ')*32, score_notice::advance(c), warm, pixel);
            left += score_notice::advance(c)*scale;
        }
    }

    bool button(const char* label, ImVec2 size, bool selected, int scale = 2, bool ship = false) const {
        if (selected) ImGui::PushStyleColor(ImGuiCol_Button, color(blue[5]));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0,0,0,0));
        const bool clicked = ImGui::Button(label, size);
        ImGui::PopStyleColor(selected ? 2 : 1);
        if (ImGui::IsItemVisible()) {
            const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            if (selected) ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x+4,b.y}, ImGui::GetColorU32(color(gold[2])));
            legend({a.x+5,a.y}, {b.x-5,b.y}, label, scale, selected, true, ship);
        }
        return clicked;
    }

    void heading(const char* label, int scale, bool warm) const {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0,0,0,0));
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        const auto a = ImGui::GetItemRectMin();
        const float height = std::max(8.f*scale, ImGui::GetTextLineHeight());
        legend(a, {a.x+ImGui::GetContentRegionAvail().x, a.y+height}, label, scale, warm, false);
        if (height > ImGui::GetTextLineHeight())
            ImGui::SetCursorPosY(ImGui::GetCursorPosY()+height-ImGui::GetTextLineHeight());
    }
};
}
