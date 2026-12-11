#include "wizard.h"
#include "wizard_widgets.h"
#include "launcher_layout.h"
#include "launcher_menu_style.h"
#include "../src/desktop/launcher_menu.h"
#include <cmath>
#include <algorithm>
#include "release_version.h"

namespace setup {
void body_text(const std::string &text, ImVec4 color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool Wizard::button(const char* text, bool primary, ImVec2 size) const {
    if (primary && (has_arcade || has_saturn)) {
        ImGui::PushStyleColor(ImGuiCol_Button, menu::color(menu::blue[5]));
        ImGui::PushStyleColor(ImGuiCol_Text, menu::color(menu::gold[3]));
    } else if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, terra_menu::color(pause_theme::focus));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.41f, .22f, .12f, 1));
    }
    const bool clicked = ImGui::Button(text, size);
    if (primary) ImGui::PopStyleColor(2);
    return clicked;
}

static bool upgrade_button(const Wizard& view, const char* label, bool full_width = false) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {22, 12});
    const bool styled = full_width || view.has_arcade || view.has_saturn;
    const float width = full_width ? -1.f : std::max(styled ? 336.f : 220.f, ImGui::CalcTextSize(label).x + 44.f);
    const ImVec2 size{width, std::max(48.f, ImGui::GetFrameHeight())};
    const bool clicked = styled
        ? menu::Art{view}.button(label, size, true)
        : terra_launcher::play_button(label, size);
    ImGui::PopStyleVar();
    return clicked;
}

void Wizard::open_update_notes() {
    if (!update.package) return;
    const auto url = release_notes_url(update.package->version, !update.notes.empty());
    if (!url.empty()) SDL_OpenURL(url.c_str());
}

Wizard::StartupUpdateAction Wizard::draw_startup_update() {
    using Action = StartupUpdateAction;
    if (!update.package) return Action::Later;
    const auto* viewport = ImGui::GetMainViewport();
    const menu::Style style;
    const menu::Art art{*this};
    const float width = std::min(520.f, viewport->WorkSize.x - 32.f);
    ImGui::GetBackgroundDrawList()->AddRectFilled(viewport->WorkPos,
        {viewport->WorkPos.x+viewport->WorkSize.x, viewport->WorkPos.y+viewport->WorkSize.y}, menu::color(0x000410));
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Always, {.5f, .5f});
    ImGui::SetNextWindowSize({width, 0}, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24, 24});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {12, 13});
    ImGui::Begin("###startup-update", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    menu::frame(3);
    const bool opening = ImGui::IsWindowAppearing();
    if (opening) ImGui::SetWindowFocus();
    Action action = Action::Wait;
    using State = LauncherUpdate::State;
    const bool downloading = update.state == State::Downloading;
    const bool installing = update.state == State::Installing;
    const bool failed = update.state == State::Failed;
    art.heading(downloading ? tr("Downloading update", "更新をダウンロード中") :
        installing ? tr("Installing update", "更新をインストール中") :
        failed ? tr("Update failed", "更新に失敗しました") : tr("Update available", "更新できます"), 3, true);
    ImGui::Separator();
    ImGui::TextWrapped("Terra Diver Enhanced Edition  %s", update.package->version.c_str());
    if (downloading) {
        // The updater already computes this fraction from the actual file size.
        ImGui::ProgressBar(update.fraction, {-1, 0});
        if (art.button(tr("Cancel download", "ダウンロードをキャンセル"), {-1, 42}, false)) update.cancel_download();
    } else if (installing) {
        // Staging has no measurable progress, so show activity without a percentage.
        ImGui::ProgressBar(-1.f - float(ImGui::GetTime()), {-1, 0}, "");
        body_text(tr("The launcher will reopen when the update is ready.", "更新後にランチャーが開きます。"), muted);
    } else {
        if (failed) body_text(update.message, error_color);
        ImGui::PushStyleColor(ImGuiCol_TextLink, accent);
        if (ImGui::TextLink(tr("What's new", "更新内容"))) action = Action::ReadNotes;
        ImGui::PopStyleColor();
        ImGui::Spacing();
        if (upgrade_button(*this, failed ? tr("Retry update", "再試行") :
                tr("Download and install", "更新する"), true)) action = Action::Install;
        if (opening) ImGui::SetKeyboardFocusHere();
        if (art.button(tr("Later", "あとで"), {-1, 40}, false) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
            action = Action::Later;
        ImGui::SetItemDefaultFocus();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return action;
}

static void changelog(const char* label, const std::vector<std::string>& notes) {
    if (notes.empty()) return;
    if (ImGui::Button(label)) ImGui::OpenPopup(label);
    if (ImGui::BeginPopup(label)) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 380.f);
        for (const auto& line : notes) ImGui::BulletText("%s", line.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
}

void Wizard::update_controls(bool other_work) {
    using State = LauncherUpdate::State;
    if (update.busy()) {
        if (update.state == State::Downloading) {
            body_text("Downloading Terra Diver Enhanced Edition " + update.package->version);
            ImGui::ProgressBar(update.fraction, {-1, 0});
            if (button("Cancel download")) update.cancel_download();
        } else body_text("Verifying and installing the update. The launcher will reopen.");
        return;
    }
    if (update.state == State::Available || (update.state == State::Failed && update.package)) {
        if (has_arcade || has_saturn) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, menu::color(menu::blue[3]));
            ImGui::PushStyleColor(ImGuiCol_Border, menu::color(menu::blue[5]));
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.07f, .23f, .23f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(.28f, .63f, .58f, 1.f));
        }
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, 10});
        ImGui::BeginChild("Update available", {0, 0},
            ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY);
        body_text(std::string(tr("Update available", "更新できます")) + "  ·  " + update.package->version, accent);
        if (update.state == State::Failed) body_text(update.message, error_color);
        ImGui::BeginDisabled(other_work || choosing_path || capturing_control());
        if (upgrade_button(*this, update.state == State::Available ? tr("Download and install", "更新する") : tr("Retry update", "再試行")) &&
            save_options()) update.upgrade();
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    } else if (!choosing_path) {
        if (page == Page::Files && update.state == State::Current && update.installed_notes.empty())
            body_text(std::string(tr("Version ", "バージョン ")) + terra_version + tr(" is up to date.", "（最新）"), muted);
        if (page == Page::Files && update.state == State::Checking) body_text(tr("Checking for updates…", "更新を確認中…"), muted);
        if (page == Page::Files && update.state == State::Failed) {
            body_text(update.message, muted);
            if (button("Check again")) update.check();
        }
    }
}

std::string Wizard::navigation_hint(bool busy) const {
    if (capturing_control()) return "Back / Select or Esc to cancel assignment";
    const bool can_go_back = choosing_path || page != (has_arcade || has_saturn ? Page::Ready : Page::Files);
    if (!pad_mode)
        return can_go_back ? tr("Arrows to move    Enter to select    Esc to go back", "矢印キー：移動　Enter：決定　Esc：戻る")
                           : tr("Arrows to move    Enter to select", "矢印キー：移動　Enter：決定");
    std::string hint = "D-pad move";
    if (!controllers.empty()) {
        auto* pad = controllers.at(active_controller);
        hint += "    " + friendly_pad(pad, SDL_GetGamepadStringForButton(SDL_GAMEPAD_BUTTON_SOUTH)) + " select";
        if (can_go_back) hint += "    " + friendly_pad(pad, SDL_GetGamepadStringForButton(SDL_GAMEPAD_BUTTON_EAST)) + " back";
    }
    if (!choosing_path && !busy) hint += "    Shoulders for tabs";
    return hint;
}

void Wizard::draw(SDL_Texture* logo) {
    const bool playable = has_arcade || has_saturn;
    const menu::Style style(playable);
    const menu::Art art{*this};
    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    constexpr float content_width = launcher_layout::preferred_width - 50.f;
    const float margin = std::max(20.f, (viewport->WorkSize.x - content_width) / 2);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {margin, 12.f});
    ImGui::Begin("###setup", nullptr, ImGuiWindowFlags_NoDecoration |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    if (playable) menu::frame(5);
    sync_play_edition();
    const bool other_work = dialog_open() || import_job.valid() || !dropped_paths.empty() || replay_transfer.valid();
    const bool busy = other_work || update.busy();
    const bool first_setup = page == Page::Files && !playable;
    const bool entry = choosing_path;
    const bool navigation = !busy && !capturing_control() && !back_owned &&
        !ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool back = navigation && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false));
    Page destination = page;
    if (back && entry) {
        close_picker();
    } else if (back && !first_setup) {
        destination = page == Page::Pilot ? return_page :
                      playable ? Page::Ready : Page::Files;
    }
    struct Tab { Page page; const char *label; };
    const auto files_label = tr("Files", "ファイル");
    const Tab tabs[] = {{Page::Ready, tr("Play", "プレイ")}, {Page::Practise, tr("Practise", "練習")},
                        {Page::GameSettings, tr("Game", "ゲーム")},
                        {Page::Controls, tr("Controls", "操作")}, {Page::Graphics, tr("Graphics", "画面")},
                        {Page::Sound, tr("Sound", "音声")}, {Page::Hud, "HUD"}, {Page::Replays, tr("Replays", "リプレイ")},
                        {Page::Leaderboards, tr("Leaderboards", "ランキング")}, {Page::Files, files_label}};
    const auto origin = ImGui::GetCursorScreenPos();
    const float banner_width = ImGui::GetContentRegionAvail().x;
    constexpr float gap = 8.f;
    const float quick_play_width = playable ? 94.f : 74.f;
    const float inset = playable ? 2.f : 10.f;
    const float edition_width = std::min(180.f, banner_width * .31f);
    const float quick_width = edition_width + gap + quick_play_width;
    const float row_height = ImGui::GetFrameHeight();
    const auto* language_label = tr("Launcher language", "ランチャーの言語");
    if (playable) ImGui::PushFont(nullptr, 16.f);
    const float language_label_width = ImGui::CalcTextSize(language_label).x;
    if (playable) ImGui::PopFont();
    const bool offer = update.package && (update.state == LauncherUpdate::State::Available ||
                                          update.state == LauncherUpdate::State::Failed);
    const auto& notes = offer && !update.notes.empty() ? update.notes : update.installed_notes;
    const bool has_notes = !entry && (offer || !notes.empty());
    const auto notes_label = std::string(tr("What's new", "更新内容")) + " · " +
        (offer ? update.package->version : std::string(terra_version));
    const float notes_width = has_notes ? gap + ImGui::CalcTextSize(notes_label.c_str()).x +
                                                  ImGui::GetStyle().FramePadding.x * 2 : 0.f;
    const float locale_width = std::clamp(banner_width - 2.f * inset - language_label_width - gap - notes_width,
                                          84.f, 108.f);
    const float secondary_width = language_label_width + gap + locale_width + notes_width;
    const bool compact_header = banner_width < (playable ? 716.f : 670.f) || viewport->WorkSize.y < 520.f;
    const float preferred_height = compact_header ? (first_setup ? 80.f : 70.f) : row_height * 2 + 20.f;
    const float banner_height = viewport->WorkSize.y < 520.f ? 66.f : preferred_height;
    const auto* website = "https://shmupdev.com/games/terra-diver-enhanced-edition";
    const auto* link = tr("Official website", "公式サイト");
    const float reserved = (compact_header ? quick_width : std::max(quick_width, secondary_width)) + 2 * inset;
    if (playable) {
        auto* draw = ImGui::GetWindowDrawList();
        const float h = banner_height - 12;
        const float w = logo ? std::round(h * logo->w / logo->h) : 0;
        const float x = origin.x + w + 14;
        const float y = origin.y + (banner_height - 52)*.5f;
        if (logo) draw->AddImage((ImTextureID)(intptr_t)logo, {origin.x,origin.y+6}, {origin.x+w,origin.y+h+6});
        std::string title = tr("MAIN MENU", "ランチャー");
        if (page == Page::Pilot) title = tr("PILOT", "パイロット");
        else if (page != Page::Ready)
            for (const auto& tab : tabs) if (tab.page == page) title = tab.label;
        for (char& c : title) if (c >= 'a' && c <= 'z') c -= 'a'-'A';
        art.legend({x,y}, {origin.x+banner_width-reserved,y+26}, title, 3, true, false);
        ImGui::Dummy({banner_width, banner_height});
        const auto next = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos({x,y+32});
        ImGui::TextLinkOpenURL(link, website);
        ImGui::SetCursorScreenPos(next);
    } else {
        terra_launcher::banner(logo, launcher_japanese ? ImGui::GetFont() : enhanced_font,
                               first_setup ? tr("Game setup", "ゲームの準備") : tr("Launcher", "ランチャー"),
                               false, website, nullptr, link, preferred_height, reserved);
    }
    if (compact_header) {
        // Still part of the header: put the secondary actions in a matching
        // full-width lower band when there isn't room next to the logo.
        const auto start = ImVec2(origin.x, origin.y + banner_height);
        const auto end = ImVec2(origin.x + banner_width, start.y + row_height + 12.f);
        if (!playable) ImGui::GetWindowDrawList()->AddRectFilledMultiColor(start, end, IM_COL32(30, 41, 73, 255),
            IM_COL32(15, 30, 48, 255), IM_COL32(15, 30, 48, 255), IM_COL32(30, 41, 73, 255));
        ImGui::Dummy({banner_width, end.y - ImGui::GetCursorScreenPos().y});
    }
    const auto below_banner = ImGui::GetCursorScreenPos();
    const auto can_play = [&](Game edition) { return edition == Game::Arcade ? has_arcade : has_saturn; };
    const bool ready_to_play = play_edition && can_play(*play_edition);
    const bool play_locked = busy || entry || capturing_control() || game_process || !pending_watch_id.empty();
    const char* chosen = !play_edition ? tr("No game files", "データ未登録") :
        *play_edition == Game::Arcade ? (has_arcade ? tr("Arcade (ST-V)", "アーケード版") :
                                                    tr("Arcade (missing)", "アーケード版なし")) :
                                       (has_saturn ? tr("Sega Saturn", "セガサターン版") :
                                                     tr("Saturn (missing)", "サターン版なし"));
    const float row_y = origin.y + (compact_header ? (banner_height - row_height) * .5f : 6.f);
    ImGui::SetCursorScreenPos({origin.x + banner_width - quick_width - inset, row_y});
    ImGui::BeginDisabled(play_locked || !playable);
    ImGui::SetNextItemWidth(edition_width);
    if (ImGui::BeginCombo("##quick-edition", chosen)) {
        for (auto edition : {Game::Arcade, Game::Saturn}) {
            const auto* label = edition == Game::Arcade ? tr("Arcade (ST-V)", "アーケード版（ST-V）")
                                                       : tr("Sega Saturn", "セガサターン版");
            const bool enabled = can_play(edition);
            const bool selected = play_edition == edition;
            ImGui::BeginDisabled(!enabled);
            if (ImGui::Selectable(label, selected)) {
                play_edition = edition;
                play_edition_chosen = true;
            }
            if (selected && enabled) ImGui::SetItemDefaultFocus();
            if (!enabled) item_tooltip(tr("Add this edition's files first.", "先にこの版のデータを取り込んでください。"), true);
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0.f, gap);
    ImGui::BeginDisabled(play_locked || !ready_to_play);
    const auto* quick_label = page == Page::Practise ? tr("Start###quick-play", "練習開始###quick-play") :
                                                      tr("Play###quick-play", "プレイ###quick-play");
    const ImVec2 quick_size{quick_play_width, row_height};
    const bool quick_play = playable ? art.button(quick_label, quick_size, true)
                                     : terra_launcher::play_button(quick_label, quick_size);
    if (!ready_to_play) item_tooltip(tr("Add game files on Files to play.", "ファイル画面でゲームデータを取り込んでください。"));
    ImGui::EndDisabled();
    ImGui::SetCursorScreenPos({origin.x + std::max(inset, banner_width - secondary_width - inset),
        origin.y + (compact_header ? banner_height + 6.f : row_height + 12.f)});
    ImGui::BeginDisabled(busy || entry);
    static const char* locales[] = {"English", "日本語"};
    int locale = launcher_japanese;
    if (playable) ImGui::PushFont(nullptr, 16.f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(language_label);
    if (playable) ImGui::PopFont();
    ImGui::SameLine(0.f, gap);
    ImGui::SetNextItemWidth(locale_width);
    if (ImGui::Combo("##launcher-language", &locale, locales, 2)) {
        try {
            Preferences launcher(files.home / "launcher.ini");
            launcher.set("interface", "language", locale ? "ja" : "en");
            launcher.save();
            launcher_japanese = locale != 0;
            error_message.clear();
        } catch (const std::exception& e) {
            error_message = launcher_japanese ? "表示言語の設定を保存できませんでした。" : e.what();
        }
    }
    ImGui::EndDisabled();
    if (has_notes) {
        ImGui::SameLine(0.f, gap);
        if (offer) {
            if (button(notes_label.c_str(), false, {0, 0})) open_update_notes();
        } else changelog(notes_label.c_str(), notes);
        if (update.state == LauncherUpdate::State::Current)
            item_tooltip(tr("You're up to date.", "最新版です。"));
    }
    ImGui::SetCursorScreenPos(below_banner);
    if (quick_play && ready_to_play && save_options())
        launch(*play_edition, false);
    update_controls(other_work || game_process || !pending_watch_id.empty());
    ImGui::BeginDisabled(update.busy());
    std::vector<Page> available;
    for (const auto& tab : tabs)
        if (playable || tab.page == Page::Files || tab.page == Page::Leaderboards || tab.page == page)
            available.push_back(tab.page);
    if (navigation && !entry) {
        const int step = int(ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) -
                         int(ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false));
        if (step) {
            const auto group = page == Page::Pilot ? Page::Leaderboards : page;
            const int at = int(std::find(available.begin(), available.end(), group) - available.begin());
            const int count = int(available.size());
            destination = available[(at + step + count) % count];
        }
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2, 6});
    if (playable) ImGui::PushFont(launcher_japanese ? nullptr : enhanced_font, 20.f);
    float tab_padding = 8.f;
    if (playable) {
        float room = banner_width;
        for (const auto& tab : tabs) room -= ImGui::CalcTextSize(tab.label).x + 2;
        if (room >= 8*IM_ARRAYSIZE(tabs)) tab_padding = std::floor(room/(2*IM_ARRAYSIZE(tabs)));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {tab_padding, 8});
    bool first = true;
    for (const auto &tab : tabs) {
        if (entry) break;
        if (std::find(available.begin(), available.end(), tab.page) == available.end()) continue;
        const auto tab_width = [&](const char* label) { return ImGui::CalcTextSize(label).x + 2 * ImGui::GetStyle().FramePadding.x; };
        // Move the pair together if the navigation wraps in a narrow window.
        const float width = tab_width(tab.label) + (tab.page == Page::Leaderboards ? 2 + tab_width(files_label) : 0);
        if (!first && ImGui::GetItemRectMax().x + 2 + width <= viewport->WorkPos.x + viewport->WorkSize.x - margin)
            ImGui::SameLine();
        first = false;
        const auto group = page == Page::Pilot ? Page::Leaderboards : page;
        const bool selected = group == tab.page;
        ImGui::BeginDisabled(busy && tab.page != page);
        if (playable) {
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? menu::color(menu::blue[5]) : IM_COL32(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_Text, menu::color(selected ? menu::gold[3] : menu::blue[10]));
            if (ImGui::Button(tab.label)) destination = tab.page;
            ImGui::PopStyleColor(2);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? terra_menu::color(pause_theme::header) : ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, terra_menu::color(pause_theme::field));
            ImGui::PushStyleColor(ImGuiCol_Text, selected ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : muted);
            if (ImGui::Button(tab.label)) destination = tab.page;
            ImGui::PopStyleColor(3);
        }
        ImGui::EndDisabled();
        if (selected) {
            const auto left = ImGui::GetItemRectMin(), right = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine({left.x + 8, right.y - 1}, {right.x - 8, right.y - 1},
                                               playable ? menu::color(menu::gold[2]) : ImGui::GetColorU32(accent), 2.f);
        }
    }
    ImGui::PopStyleVar(2);
    if (playable) ImGui::PopFont();
    if (destination != page && save_options()) show_page(destination);
    if (!entry) ImGui::Separator();
    const auto hint = navigation_hint(busy);
    const bool show_pilot = !entry && page == Page::Ready && play_edition && can_play(*play_edition);
    std::string pilot_prefix;
    const char* pilot_link_label = tr("Change pilot", "変更する");
    const char* pilot_suffix = tr(")", "）");
    const char* share_label = nullptr;
    const float footer_width = ImGui::GetContentRegionAvail().x;
    float pilot_width = 0.f, share_width = 0.f, hint_width = footer_width;
    float footer_height = ImGui::GetFrameHeightWithSpacing();
    if (show_pilot) {
        const auto pilot = preferences.leaderboard_name();
        pilot_prefix = pilot.empty() ? tr("(No pilot set up, ", "（パイロット未設定、")
            : std::string(tr("(Pilot: ", "（パイロット：")) + pilot + tr(", ", "、");
        share_label = sharing_scores() ? tr("Share scores and replays: On", "スコアとリプレイの公開：オン")
                                       : tr("Share scores and replays: Off", "スコアとリプレイの公開：オフ");
        ImGui::PushFont(nullptr, 16.f);
        pilot_width = ImGui::CalcTextSize(pilot_prefix.c_str()).x + ImGui::CalcTextSize(pilot_link_label).x +
                      ImGui::CalcTextSize(pilot_suffix).x;
        share_width = ImGui::CalcTextSize(share_label).x;
        hint_width = std::max(1.f, footer_width - std::max(pilot_width, share_width) - gap);
        const float hint_height = ImGui::CalcTextSize(hint.c_str(), nullptr, false, hint_width).y;
        footer_height = std::max(hint_height, ImGui::GetTextLineHeightWithSpacing() + ImGui::GetTextLineHeight()) +
                        2 * ImGui::GetStyle().ItemSpacing.y + 1.f;
        ImGui::PopFont();
    }
    ImGui::PushID(choosing_path ? 101 : static_cast<int>(page));
    ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextPadding, {0, 5});
    ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextBorderSize, 1.f);
    ImGui::BeginChild("content", {0, -footer_height}, ImGuiChildFlags_NavFlattened);
    if (focus_content) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
        focus_content = false;
    }
    if (choosing_path) controller_files();
    else switch (page) {
    case Page::Files: files_page(); break;
    case Page::Controls: controls_page(); break;
    case Page::Graphics: graphics_page(); break;
    case Page::Sound: sound_page(); break;
    case Page::Hud: hud_page(); break;
    case Page::Ready: ready_page(); break;
    case Page::Practise: practise_page(); break;
    case Page::GameSettings: game_settings_page(); break;
    case Page::Pilot:
        ImGui::SeparatorText(tr("Pilot", "パイロット"));
        score_setup();
        if (button(tr("Back", "戻る"))) show_page(return_page);
        if (!feedback.empty()) body_text(feedback, accent);
        break;
    case Page::Leaderboards: leaderboards_page(); break;
    case Page::Replays: replays_page(); break;
    }
    if (!error_message.empty() && (page != Page::Files || choosing_path)) body_text(error_message, error_color);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::EndDisabled();
    ImGui::PopID();
    ImGui::Separator();
    if (show_pilot) {
        ImGui::PushFont(nullptr, 16.f);
        const float left = ImGui::GetCursorPosX();
        const float top = ImGui::GetCursorPosY();
        ImGui::PushTextWrapPos(left + hint_width);
        ImGui::TextColored(muted, "%s", hint.c_str());
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPos({left + footer_width - pilot_width, top});
        ImGui::TextColored(muted, "%s", pilot_prefix.c_str());
        ImGui::SameLine(0, 0);
        ImGui::BeginDisabled(update.busy());
        ImGui::PushStyleColor(ImGuiCol_TextLink, accent);
        const bool open_pilot = ImGui::TextLink(pilot_link_label);
        ImGui::PopStyleColor();
        ImGui::EndDisabled();
        ImGui::SameLine(0, 0);
        ImGui::TextColored(muted, "%s", pilot_suffix);
        ImGui::SetCursorPosX(left + footer_width - share_width);
        ImGui::TextColored(muted, "%s", share_label);
        ImGui::PopFont();
        if (open_pilot) show_page(Page::Pilot);
    } else {
        body_text(hint, muted);
    }
    back_owned = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || ImGui::GetIO().WantTextInput ||
                 ImGui::IsAnyItemActive() || capturing_control();
    ImGui::End();
    if (!score_toast.text.empty() && SDL_GetTicks() < toast_until) {
        const auto result = score_notice::present(score_toast.icon, score_toast.text);
        auto* draw = ImGui::GetForegroundDrawList();
        const float scale = std::clamp(std::round(viewport->WorkSize.y / 360.f), 1.f, 4.f);
        const int card_width = score_notice::card_width(result);
        const float x = viewport->WorkPos.x + viewport->WorkSize.x - (card_width + 6) * scale;
        const float y = viewport->WorkPos.y + viewport->WorkSize.y - (score_notice::card_height + 6) * scale;
        auto fill = [&](int dx, int dy, int w, int h, uint32_t rgb) {
            draw->AddRectFilled({x + dx * scale, y + dy * scale}, {x + (dx+w) * scale, y + (dy+h) * scale},
                                IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255));
        };
        if (score_font) {
            score_notice::draw_card(result, *score_font, fill);
        } else {
            // A queued result can arrive before the first game in this session.
            fill(0, 0, card_width, score_notice::card_height, score_notice::hud_ink[2]);
            auto row = [&](std::string_view text, int center, float px, ImU32 color) {
                const auto* end = text.data() + text.size();
                const float width = enhanced_font->CalcTextSizeA(px, FLT_MAX, 0, text.data(), end).x;
                const float fit = scale * std::min(1.f, (card_width - 8) / std::max(1.f, width));
                draw->AddText(enhanced_font, px * fit, {x + (card_width * scale - width * fit) / 2,
                              y + center * scale - px * fit / 2}, color, text.data(), end);
            };
            row(result.heading, 9, 11, IM_COL32(248, 192, 0, 255));
            row(result.number, 23, 18, IM_COL32(224, 232, 248, 255));
            row(score_notice::placement_line(result), 37, 11, IM_COL32(248, 192, 0, 255));
        }
    }
}
} // namespace setup
