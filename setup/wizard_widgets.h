#pragma once
#include "../src/desktop/menu_style.h"
#include <string>

namespace setup {
inline const auto muted = terra_menu::color(pause_theme::muted), accent = terra_menu::color(pause_theme::gold);
inline const ImVec4 error_color{1, .71f, .59f, 1};
void body_text(const std::string &text, ImVec4 color = terra_menu::color(pause_theme::ink));
bool button(const char *text, bool primary = false, ImVec2 size = {0, 40});

// Let ImGui arbitrate the current input device. A focused item can still
// retain its keyboard ID after the pointer moves to a different control.
inline void item_tooltip(const char* text, bool popup_item = false, ImGuiHoveredFlags extra = 0) {
    if (!ImGui::IsItemVisible() || ImGui::IsItemActive() ||
        (!popup_item && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))) return;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoSharedDelay | extra))
        ImGui::SetTooltip("%s", text);
}

// Call after the scoring group so its label and both choices share one hint.
inline void bomb_scoring_tooltip(bool japanese, const char* note = nullptr) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoNavOverride) ||
        !ImGui::BeginTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 25.f);
    ImGui::TextUnformatted(japanese ?
        "オリジナルは発売時の得点ルールを使用します。" :
        "Original uses the released Arcade and Saturn scoring rules.");
    ImGui::TextUnformatted(japanese ?
        "修正版は抜けていたボムボーナスを復元します。1回の上限は32,000点で、ボムを8個以上持てます。" :
        "Fixed restores skipped bomb bonuses, caps each at 32,000, and lets you carry more than seven bombs.");
    if (note) ImGui::TextUnformatted(note);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// Only the closed combo has an anchor hint. When it closes, wait for the
// pointer or keyboard/controller focus to actually leave before rearming it.
inline bool combo_with_tooltip(const char* id, const char* value, const char* hint, ImGuiComboFlags flags = 0) {
    auto* state = ImGui::GetStateStorage();
    ImGui::PushID(id);
    const auto gate = ImGui::GetID("###combo-tooltip-gate");
    ImGui::PopID();
    const int frame = ImGui::GetFrameCount();
    if (ImGui::BeginCombo(id, value, flags)) {
        state->SetInt(gate, frame);
        return true;
    }
    // A combo drawn in a new panel starts with a fresh hover policy. During
    // a real close, allow overlap here so one frame of popup geometry doesn't
    // mistakenly count a stationary pointer as leaving the combo.
    if (state->GetInt(gate, -2) == frame - 1 &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem |
                             ImGuiHoveredFlags_AllowWhenOverlappedByWindow | ImGuiHoveredFlags_AllowWhenDisabled)) {
        state->SetInt(gate, frame);
    } else item_tooltip(hint);
    return false;
}
} // namespace setup
