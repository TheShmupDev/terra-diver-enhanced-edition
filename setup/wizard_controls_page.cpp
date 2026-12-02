#include "wizard.h"
#include "wizard_widgets.h"

namespace setup {
void Wizard::controls_page() {
    if (quick_controls.active()) {
        body_text("Quick Setup", accent);
        body_text(quick_controls.prompt());
        body_text(!quick_controls.step ? "Press a key or use your controller." :
                  quick_controls.gamepad ? "Use the same controller." : "Press a key.");
        if (!feedback.empty()) body_text(feedback, muted);
        if (button("Cancel")) select_control(-1, false);
        return;
    }
    if (button("Quick Setup", true)) {
        select_control(-1, false);
        quick_arcade = has_arcade && (!has_saturn || quick_arcade);
        quick_controls.begin();
    }
    if (has_arcade && has_saturn) {
        if (ImGui::RadioButton((std::string("ST-V Arcade / ") + terra_game_title).c_str(), quick_arcade)) quick_arcade = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("Saturn", !quick_arcade)) quick_arcade = false;
    }
    if (!controllers.empty()) body_text(SDL_GetGamepadName(controllers.at(active_controller)), accent);
    body_text(feedback.empty() ? "Select a binding to change it." : feedback, muted);
    const auto rows = control_rows();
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
            ImGui::TextUnformatted(row.name);
            auto draw_binding_button = [&](const std::string &value, bool pad) {
                ImGui::TableNextColumn();
                ImGui::PushID(pad ? "pad" : "key");
                const bool chosen = binding_index == binding && binding_gamepad == pad;
                if (chosen) ImGui::PushStyleColor(ImGuiCol_Button, terra_menu::color(pause_theme::focus));
                const std::string label = chosen ? (pad ? "Press a button..." : "Press a key...") : value;
                if (ImGui::Button((label + "###binding").c_str(), {-1, 0})) {
                    select_control(binding, pad);
                    feedback = "Press the new input. Back / Select or Esc cancels.";
                }
                if (chosen) ImGui::PopStyleColor();
                ImGui::PopID();
            };
            auto key = preferences.get("keyboard", binding_key(binding == coin_binding ? saturn_x : binding), keyboard_default(binding));
            draw_binding_button(key.empty() ? "Unassigned" : key == "Return" ? "Enter" : key, false);
            if (!controllers.empty()) {
                auto *pad = controllers.at(active_controller);
                auto name = gamepad_binding(active_controller, binding);
                draw_binding_button(name.empty() ? "Unassigned" : friendly_pad(pad, name), true);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
} // namespace setup
