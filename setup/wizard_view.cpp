#include "wizard.h"
#include "wizard_widgets.h"
#include <algorithm>

namespace setup {
void body_text(const std::string &text, ImVec4 color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}
bool button(const char *text, bool primary, ImVec2 size) {
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.21f, .49f, .42f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.25f, .60f, .50f, 1));
    }
    const bool clicked = ImGui::Button(text, size);
    if (primary)
        ImGui::PopStyleColor(2);
    return clicked;
}

void Wizard::draw() {
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const float margin = std::max(28.f, (viewport->WorkSize.x - 608.f) / 2);
    const bool compact = viewport->WorkSize.y <= 520.f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {margin, compact ? 16.f : 24.f});
    ImGui::Begin("Terra Diver setup", nullptr, ImGuiWindowFlags_NoDecoration |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    const Page current = page;
    const bool in_files = current == Page::Disc;
    const bool has_back = current != Page::Ready && (current != Page::Setup || has_saturn || has_arcade);
    if (current == Page::Ready || current == Page::Setup) {
        const float space = viewport->WorkSize.y - 265.f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::clamp(space / 3, 0.f, 72.f));
    }
    const char *heading = current == Page::Ready ? "Terra Diver" :
                          current == Page::Setup ? "Game setup" :
                          current == Page::Replays ? "Replays" :
                          current == Page::Controls ? "Controls" :
                          current == Page::Picture ? "Picture & sound" :
                          editing_files ? (importing == Game::PlayStation ? "Obu ship" : importing == Game::Arcade ? "ST-V Arcade files" : "Saturn files") :
                          "Game files";
    ImGui::PushFont(nullptr, 32);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(heading);
    ImGui::PopFont();
    if (has_back) {
        ImGui::SameLine();
        const float width = current == Page::Controls ? 140.f : 88.f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
        const bool busy = replay_transfer.valid() || import_job.valid() || !dropped_paths.empty() || dialog_open();
        ImGui::BeginDisabled(busy);
        const bool back = !busy && binding_index < 0 && !ImGui::GetIO().WantTextInput &&
                          !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
                          (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                           ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
        if (current == Page::Controls) {
            if (button("Back to game", true, {width, 40})) show_page(Page::Ready);
        } else if (current == Page::Replays || current == Page::Setup) {
            if (button("Back", false, {88, 40}) || back) show_page(Page::Ready);
        } else if (in_files && (button("Back", false, {88, 40}) || back)) {
            if (editing_files) {
                editing_files = false;
                arcade_files = {};
                show_page(Page::Disc);
            } else {
                show_page(Page::Setup);
            }
        } else if (!in_files && (button("Done", true, {88, 40}) || back)) {
            save_options();
        }
        ImGui::EndDisabled();
    }
    ImGui::Spacing();
    ImGui::PushID(static_cast<int>(current));
    ImGui::BeginChild(in_files && editing_files ? "import" : "content", {0, 0}, ImGuiChildFlags_NavFlattened);
    if (focus_content && page == current && current != Page::Controls) {
        ImGui::SetKeyboardFocusHere();
        focus_content = false;
    }
    switch (current) {
    case Page::Setup: setup_page(); break;
    case Page::Disc: files_page(); break;
    case Page::Controls: controls_page(); break;
    case Page::Picture: picture_page(); break;
    case Page::Ready: ready_page(); break;
    case Page::Replays: replays_page(); break;
    }
    if (!error_message.empty())
        body_text(error_message, error_color);
    ImGui::EndChild();
    ImGui::PopID();

    ImGui::End();
}

} // namespace setup
