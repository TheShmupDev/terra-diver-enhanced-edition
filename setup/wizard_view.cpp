#include "wizard.h"
#include "wizard_widgets.h"
#include "../src/desktop/launcher_menu.h"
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
        ImGui::PushStyleColor(ImGuiCol_Button, terra_menu::color(pause_theme::focus));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.41f, .22f, .12f, 1));
    }
    const bool clicked = ImGui::Button(text, size);
    if (primary) ImGui::PopStyleColor(2);
    return clicked;
}

void Wizard::draw(SDL_Texture* logo) {
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const float margin = std::max(20.f, (viewport->WorkSize.x - 790.f) / 2);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {margin, 18.f});
    ImGui::Begin("###setup", nullptr, ImGuiWindowFlags_NoDecoration |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    const bool playable = has_arcade || has_saturn;
    const bool busy = dialog_open() || import_job.valid() || !dropped_paths.empty() || replay_transfer.valid();
    const bool first_setup = page == Page::Files && (!playable || quick_install);
    const bool entry = editing_name || choosing_path;
    const bool navigation = (!busy || editing_name) && !capturing_control() && !back_owned &&
        !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool back = navigation && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false));
    Page destination = page;
    if (back && entry) {
        editing_name = false;
        close_picker();
    } else if (back && !first_setup) {
        destination = (page == Page::OnlineReplays || page == Page::LeaderboardSettings) ? return_page :
                      playable ? Page::Ready : Page::Files;
    }
    const bool show_exit = !entry && !busy && !capturing_control() &&
        (first_setup || page == (playable ? Page::Ready : Page::Files));
    if (terra_launcher::banner(logo, enhanced_font, first_setup ? "Game setup" :
                               page == Page::Ready && !entry ? "Select edition" : "Launcher", show_exit))
        quit_requested = true;
    struct Tab { Page page; const char *label; };
    constexpr Tab tabs[] = {{Page::Ready, "Play"}, {Page::GameSettings, "Game settings"}, {Page::Controls, "Controls"},
                            {Page::Picture, "Picture & sound"}, {Page::Experimental, "Experimental"},
                            {Page::Replays, "Replays"}, {Page::Files, "Files"}};
    std::vector<Page> available;
    for (const auto& tab : tabs)
        if (playable || tab.page == Page::Files || tab.page == Page::Experimental || tab.page == Page::Replays)
            available.push_back(tab.page);
    if (navigation && !first_setup && !entry) {
        const int step = int(ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) -
                         int(ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false));
        if (step) {
            const auto group = page == Page::OnlineReplays || page == Page::LeaderboardSettings ? return_page : page;
            const int at = int(std::find(available.begin(), available.end(), group) - available.begin());
            const int count = int(available.size());
            destination = available[(at + step + count) % count];
        }
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2, 6});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8, 8});
    bool first = true;
    for (const auto &tab : tabs) {
        if (first_setup || entry) break;
        if (!playable && tab.page != Page::Files && tab.page != Page::Experimental && tab.page != Page::Replays) continue;
        const float button_width = ImGui::CalcTextSize(tab.label).x + 2 * ImGui::GetStyle().FramePadding.x;
        if (!first && ImGui::GetItemRectMax().x + 2 + button_width <= viewport->WorkPos.x + viewport->WorkSize.x - margin)
            ImGui::SameLine();
        first = false;
        const bool selected = page == tab.page || (tab.page == return_page && (page == Page::OnlineReplays || page == Page::LeaderboardSettings));
        ImGui::BeginDisabled(busy && tab.page != page);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : muted);
        if (ImGui::Button(tab.label)) destination = tab.page;
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();
        if (selected) {
            const auto left = ImGui::GetItemRectMin(), right = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine({left.x + 8, right.y - 1}, {right.x - 8, right.y - 1},
                                               ImGui::GetColorU32(accent), 2.f);
        }
    }
    ImGui::PopStyleVar(2);
    if (destination != page && (page != Page::Picture || save_options())) {
        show_page(destination);
    }
    ImGui::Dummy({0, 5});
    ImGui::PushID(editing_name ? 100 : choosing_path ? 101 : static_cast<int>(page));
    ImGui::BeginChild("content", {0, -ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_NavFlattened);
    if (focus_content) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
        focus_content = false;
    }
    if (editing_name) name_editor();
    else if (choosing_path) controller_files();
    else switch (page) {
    case Page::Files: files_page(); break;
    case Page::Controls: controls_page(); break;
    case Page::Picture: picture_page(); break;
    case Page::Ready: ready_page(); break;
    case Page::GameSettings: game_settings_page(); break;
    case Page::LeaderboardSettings:
        ImGui::SeparatorText("Leaderboard settings");
        score_setup();
        if (!feedback.empty()) body_text(feedback, accent);
        break;
    case Page::OnlineReplays: online_replays_page(); break;
    case Page::Replays: replays_page(); break;
    case Page::Experimental: experimental_page(); break;
    }
    if (!error_message.empty()) body_text(error_message, error_color);
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::Separator();
    if (capturing_control())
        body_text("Back / Select or Esc to cancel assignment", muted);
    else if (pad_mode) {
        std::string hint = "D-pad move";
        if (!controllers.empty()) {
            auto* pad = controllers.at(active_controller);
            hint += "    " + friendly_pad(pad, SDL_GetGamepadStringForButton(SDL_GAMEPAD_BUTTON_SOUTH)) + " select";
            if (entry || (!first_setup && page != (playable ? Page::Ready : Page::Files)))
                hint += "    " + friendly_pad(pad, SDL_GetGamepadStringForButton(SDL_GAMEPAD_BUTTON_EAST)) + " back";
        }
        if (!first_setup && !entry && !busy) hint += "    Shoulders for tabs";
        body_text(hint, muted);
    } else body_text(entry || (!first_setup && page != (playable ? Page::Ready : Page::Files)) ?
                     "Arrows to move    Enter to select    Esc to go back" : "Arrows to move    Enter to select", muted);
    back_owned = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || ImGui::GetIO().WantTextInput ||
                 ImGui::IsAnyItemActive() || capturing_control();
    ImGui::End();
    if (!score_toast.text.empty() && SDL_GetTicks() < toast_until) {
        ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x - 14,
                                 viewport->WorkPos.y + viewport->WorkSize.y - 14}, ImGuiCond_Always, {1, 1});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {22, 18});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, terra_menu::color(pause_theme::panel));
        ImGui::Begin("##highscore-toast", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_NoSavedSettings);
        const auto p = ImGui::GetWindowPos();
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(p, {p.x + ImGui::GetWindowWidth(), p.y + 3},
                            ImGui::GetColorU32(terra_menu::color(pause_theme::ember)));
        ImGui::PushFont(enhanced_font, 30);
        const auto origin = ImGui::GetCursorScreenPos();
        const float size = ImGui::GetTextLineHeight();
        const auto gold = terra_menu::color(pause_theme::gold);
        if (score_toast.icon != score_notice::Icon::None) {
            score_notice::draw(score_toast.icon, origin.x, origin.y, size,
                [&](float x, float y, float w, float h) {
                    draw->AddRectFilled({x,y}, {x+w,y+h}, ImGui::GetColorU32(gold));
                });
            ImGui::Dummy({size, size});
            ImGui::SameLine();
        }
        const auto notice = score_notice::present(score_toast.icon, score_toast.text);
        ImGui::TextColored(gold, "%.*s", int(notice.heading.size()), notice.heading.data());
        ImGui::PopFont();
        const auto highlight = terra_menu::color(pause_theme::highlight);
        const float width = std::min(460.f, viewport->WorkSize.x - 72);
        if (!notice.number.empty()) {
            const float natural = enhanced_font->CalcTextSizeA(52, FLT_MAX, 0, notice.number.data(),
                                                               notice.number.data() + notice.number.size()).x;
            ImGui::PushFont(enhanced_font, 52 * std::min(1.f, width / natural));
            ImGui::TextColored(highlight, "%.*s", int(notice.number.size()), notice.number.data());
            ImGui::PopFont();
        }
        ImGui::PushFont(enhanced_font, 28);
        auto measure = [&](std::string_view run) {
            return ImGui::CalcTextSize(run.data(), run.data() + run.size()).x;
        };
        for (const auto& line : score_notice::wrap_lines(notice.details, width, measure)) {
            auto cursor = ImGui::GetCursorScreenPos();
            const float start = cursor.x;
            score_notice::colored_numbers(line, [&](std::string_view span, bool numeric) {
                const auto color = numeric ? ImGui::GetColorU32(highlight) : ImGui::GetColorU32(ImGuiCol_Text);
                draw->AddText(cursor, color, span.data(), span.data() + span.size());
                cursor.x += measure(span);
            });
            ImGui::Dummy({cursor.x - start, ImGui::GetTextLineHeight()});
        }
        ImGui::PopFont();
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
}
} // namespace setup
