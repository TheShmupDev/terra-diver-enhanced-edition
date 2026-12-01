#include "wizard.h"
#include "wizard_widgets.h"

namespace setup {
void body_text(const std::string &text, ImVec4 color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
void title(const char *text) {
    ImGui::PushFont(nullptr, 34);
    body_text(text);
    ImGui::PopFont();
    ImGui::Spacing();
}
void label(const char *text) {
    ImGui::Spacing();
    ImGui::PushFont(nullptr, 20);
    body_text(text);
    ImGui::PopFont();
}
bool button(const char *text, bool primary) {
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.21f, .49f, .42f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.25f, .60f, .50f, 1));
    }
    const bool clicked = ImGui::Button(text, ImVec2(0, 40));
    if (primary)
        ImGui::PopStyleColor(2);
    return clicked;
}

void Wizard::draw() {
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Terra Diver setup", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);
    body_text("TERRA DIVER", mint);
    ImGui::SameLine();
    ImGui::TextDisabled(" /  Setup");
    ImGui::Spacing();
    if (page != Page::Ready && !(page == Page::Disc && managing_games)) {
        const int current_step = int(page);
        body_text("Step " + std::to_string(current_step + 1) + " of 3", muted);
        const auto position = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        for (int step = 0; step < 3; ++step)
            ImGui::GetWindowDrawList()->AddRectFilled(
                {position.x + step * width / 3, position.y},
                {position.x + (step + 1) * width / 3 - 5, position.y + 3},
                step <= current_step ? IM_COL32(111, 209, 180, 255) : IM_COL32(53, 69, 77, 255));
        ImGui::Dummy({0, 8});
    }
    ImGui::BeginChild("content", ImVec2(0, -62), ImGuiChildFlags_None);
    switch (page) {
    case Page::Disc:
        files_page();
        break;
    case Page::Controls:
        controls_page();
        break;
    case Page::Picture:
        picture_page();
        break;
    case Page::Ready:
        ready_page();
        break;
    }
    if (!error_message.empty()) {
        ImGui::Spacing();
        body_text(error_message, error_color);
    }
    ImGui::EndChild();
    ImGui::Separator();
    ImGui::Spacing();
    if (page == Page::Controls || page == Page::Picture) {
        if (button("Back"))
            show_page(page == Page::Controls ? Page::Disc : Page::Controls);
    }
    if (page != Page::Ready) {
        if (page == Page::Disc)
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - 150);
        else
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 150);
        ImGui::BeginDisabled((!has_saturn && !has_arcade && !(has_ps && ps_enabled)) || import_job.valid() || !dropped_paths.empty() ||
                             dialog_open());
        bool finish = page == Page::Picture || (page == Page::Disc && (managing_games || (!has_saturn && !has_arcade && ps_enabled)));
        if (ImGui::Button(finish ? "Done" : "Continue", {150, 40})) {
            if (finish)
                finish_setup();
            else if (page == Page::Disc)
                show_page(Page::Controls);
            else if (page == Page::Controls)
                show_page(Page::Picture);
        }
        ImGui::EndDisabled();
        if (focus_next) {
            ImGui::SetItemDefaultFocus();
            focus_next = false;
        }
    }
    ImGui::End();
}

} // namespace setup
