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
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.20f, .43f, .36f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.24f, .52f, .43f, 1));
    }
    const bool clicked = ImGui::Button(text, size);
    if (primary) ImGui::PopStyleColor(2);
    return clicked;
}

void Wizard::draw() {
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const float margin = std::max(20.f, (viewport->WorkSize.x - 608.f) / 2);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {margin, 18.f});
    ImGui::Begin("Terra Diver setup", nullptr, ImGuiWindowFlags_NoDecoration |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    ImGui::PushFont(nullptr, 30);
    ImGui::TextUnformatted("Terra Diver");
    ImGui::PopFont();

    const bool playable = has_arcade || has_saturn;
    const bool busy = dialog_open() || import_job.valid() || !dropped_paths.empty() || replay_transfer.valid();
    const bool first_setup = preferences.get("online", "automatic_scores", "").empty();
    const bool back = !busy && playable && page != Page::Ready && page != Page::Controls &&
                      !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
                      (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
    Page destination = back ? ((page == Page::OnlineReplays || page == Page::LeaderboardSettings) ? Page::Replays : Page::Ready) : page;
    struct Tab { Page page; const char *label; };
    constexpr Tab tabs[] = {{Page::Ready, "Play"}, {Page::Files, "Files"}, {Page::Controls, "Controls"},
                            {Page::Picture, "Picture & sound"}, {Page::Replays, "Replays"},
                            {Page::Experimental, "Experimental"}};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2, 6});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8, 8});
    bool first = true;
    for (const auto &tab : tabs) {
        if (first_setup) break;
        if (!playable && tab.page != Page::Files && tab.page != Page::Experimental && tab.page != Page::Replays) continue;
        if (!first) ImGui::SameLine();
        first = false;
        const bool selected = page == tab.page || (tab.page == Page::Replays && (page == Page::OnlineReplays || page == Page::LeaderboardSettings));
        ImGui::BeginDisabled(busy && tab.page != page);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : muted);
        if (ImGui::Button(tab.label)) destination = tab.page;
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();
        if (selected) {
            const auto left = ImGui::GetItemRectMin(), right = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine({left.x + 8, right.y - 1}, {right.x - 8, right.y - 1},
                                               ImGui::GetColorU32(mint), 2.f);
        }
    }
    ImGui::PopStyleVar(2);
    if (destination != page && (page != Page::Picture || save_options())) {
        show_page(destination);
    }
    ImGui::Dummy({0, 5});
    ImGui::PushID(static_cast<int>(page));
    ImGui::BeginChild("content", {0, 0}, ImGuiChildFlags_NavFlattened);
    if (focus_content) {
        ImGui::SetKeyboardFocusHere();
        if (page == Page::Ready) ImGui::SetNavCursorVisible(true);
        focus_content = false;
    }
    if (first_setup)
        score_setup();
    else switch (page) {
    case Page::Files: files_page(); break;
    case Page::Controls: controls_page(); break;
    case Page::Picture: picture_page(); break;
    case Page::Ready: ready_page(); break;
    case Page::LeaderboardSettings:
        score_setup();
        if (!feedback.empty()) body_text(feedback, mint);
        break;
    case Page::OnlineReplays: online_replays_page(); break;
    case Page::Replays: replays_page(); break;
    case Page::Experimental: experimental_page(); break;
    }
    if (!error_message.empty()) body_text(error_message, error_color);
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::End();
    if (!score_toast.empty() && SDL_GetTicks() < toast_until) {
        ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - 14,
                                 viewport->WorkPos.y + viewport->WorkSize.y - 14}, ImGuiCond_Always, {1, 1});
        ImGui::SetNextWindowBgAlpha(.97f);
        ImGui::Begin("##highscore-toast", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(mint, "Online highscore");
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(360.f, viewport->WorkSize.x - 64));
        ImGui::TextUnformatted(score_toast.c_str());
        ImGui::PopTextWrapPos();
        ImGui::End();
    }
}
} // namespace setup
