#include "wizard.h"
#include "wizard_widgets.h"
#include <algorithm>

namespace setup {
void Wizard::controls_page() {
    if (!controllers.empty())
        body_text(SDL_GetGamepadName(controllers.begin()->second), mint);
    const auto rows = control_rows();
    const auto selected = std::find_if(rows.begin(), rows.end(), [&](const ControlRow &row) { return row.binding == binding_index; });
    const std::string hint = selected == rows.end() ? "All set." : std::string("Press a key or button for ") + selected->name + ".";
    body_text(feedback.empty() ? hint : feedback);
    if (ImGui::BeginTable("bindings", controllers.empty() ? 2 : 3, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.35f);
        ImGui::TableSetupColumn("Keyboard");
        if (!controllers.empty())
            ImGui::TableSetupColumn("Controller");
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        body_text("Action", muted);
        ImGui::TableNextColumn();
        body_text("Keyboard", muted);
        if (!controllers.empty()) {
            ImGui::TableNextColumn();
            body_text("Controller", muted);
        }
        for (const auto &row : rows) {
            const int binding = row.binding;
            ImGui::PushID(binding);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(row.name)) select_control(binding, binding_gamepad);
            if (binding_index == binding) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(35, 71, 64, 255));
                if (scroll_to_binding && !ImGui::IsItemVisible())
                    ImGui::SetScrollHereY();
                scroll_to_binding = false;
            }
            auto draw_binding_button = [&](const std::string &value, bool pad) {
                ImGui::TableNextColumn();
                ImGui::PushID(pad ? "pad" : "key");
                const bool chosen = binding_index == binding && binding_gamepad == pad;
                if (chosen) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.21f, .49f, .42f, 1));
                if (ImGui::Button((value + "###binding").c_str(), {-1, 0})) select_control(binding, pad);
                if (chosen) ImGui::PopStyleColor();
                ImGui::PopID();
            };
            auto key = preferences.get("keyboard", binding_key(binding == coin_binding ? saturn_x : binding), keyboard_default(binding));
            draw_binding_button(key.empty() ? "Unassigned" : key == "Return" ? "Enter" : key, false);
            if (!controllers.empty()) {
                auto [id, pad] = *controllers.begin();
                auto name = gamepad_binding(id, binding);
                draw_binding_button(name.empty() ? "Unassigned" : friendly_pad(pad, name), true);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
} // namespace setup
