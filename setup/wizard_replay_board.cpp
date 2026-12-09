#include "wizard.h"
#include "../src/desktop/ship_icons.h"
#include "../src/desktop/launcher_menu.h"
#include "../src/scoring_fixes.h"
#include "wizard_widgets.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <string_view>

namespace setup {

static constexpr const char* scoring_fixes_keys[] = {"off", "on"};
static bool scoring_control(int& mode, bool japanese) {
    static constexpr const char* japanese_names[] = {"オリジナル", "修正版"};
    const auto& names = japanese ? japanese_names : terra_scoring::names;
    assert(mode >= 0 && mode < IM_ARRAYSIZE(scoring_fixes_keys));
    bool changed = false;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(japanese ? terra_scoring::label_ja : terra_scoring::label);
    for (int pick = 0; pick < IM_ARRAYSIZE(names); ++pick) {
        ImGui::SameLine();
        if (button(names[pick], pick == mode, {0, 0}) && pick != mode) {
            mode = pick;
            changed = true;
        }
    }
    const char* help_label = japanese ? "ルールの説明" : "About the rules";
    const auto& style = ImGui::GetStyle();
    const float end_x = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float help_width = ImGui::CalcTextSize(help_label).x + 2 * style.FramePadding.x;
    if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + help_width <= end_x)
        ImGui::SameLine();
    if (button(help_label, false, {0, 0})) ImGui::OpenPopup("Leaderboard scoring rules");
    if (ImGui::BeginPopup("Leaderboard scoring rules")) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 23);
        ImGui::TextUnformatted(japanese ?
            "オリジナルはアーケード／セガサターンの発売時のルールです。修正版は本来のボム得点ルールです。" :
            "Original keeps the released Arcade/Saturn rules. Fixed restores the intended bomb scoring.");
        ImGui::TextUnformatted(japanese ?
            "一部の古いアーケード記録には、修正が一部だけ適用されています。" :
            "Some older Arcade runs used only a subset of the fixes.");
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
    return changed;
}

static std::string displayed_scoring_mode(const OnlineRun& run) {
    constexpr std::string_view prefix = " · Scoring fixes ";
    const auto position = run.details.rfind(prefix);
    return position == std::string::npos ? "" : run.details.substr(position + 4);
}

static constexpr const char* settings[] = {"all", "slowdown", "no-slowdown", "original", "four-ships", "reduced-lag", "bonus-step", "bonus-cap", "bomb-stock"};

static void ship_marker(unsigned ship) {
    if (ship) {
        const auto pos = ImGui::GetCursorScreenPos();
        const float scale = ImGui::GetTextLineHeight() / ship_icon::height;
        auto* draw = ImGui::GetWindowDrawList();
        ship_icon::draw(ship, pos.x, pos.y, scale, [&](const SDL_FRect& r, unsigned rgb) {
            draw->AddRectFilled({r.x, r.y}, {r.x+r.w, r.y+r.h}, IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255));
        });
        ImGui::Dummy({ship_icon::width*scale, ship_icon::height*scale});
        ImGui::SameLine();
    }
}

void Wizard::refresh_top_ten() {
    const int mode = top_scoring_fixes[top_edition];
    auto& board = top_tens[top_edition * 2 + mode];
    if (board.request.valid()) return;
    board.error.clear();
    // Top 10 is the compact Standard preview. Apply the same comparison
    // to explicit edition filters; the full board has the level picker.
    const int level = difficulty_for_request(transfer_difficulty_choice(standard_difficulty_choice, 0, top_edition),
                                             top_edition);
    board.request = std::async(std::launch::async, [home=files.home, key=board_edition_filters[top_edition],
                              rules=scoring_fixes_keys[mode], level] {
        auto result = fetch_replay_board(1, home, key, "all", level, rules);
        if (result.runs.size() > 10) result.runs.resize(10);
        return result;
    });
}

void Wizard::leaderboards_page() {
    using namespace std::chrono_literals;
    ImGui::BeginDisabled(replay_transfer.valid());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Top 10");
    ImGui::SameLine();
    if (button("Full leaderboard", false, {0, 0})) show_page(Page::OnlineReplays);
    const bool linked = pilot_linked();
    const auto* pilot_label = linked ? tr("Pilot###leaderboards-pilot", "パイロット###leaderboards-pilot") :
                                      tr("Set up pilot###leaderboards-pilot", "パイロットを設定###leaderboards-pilot");
    const float pilot_width = ImGui::CalcTextSize(pilot_label, nullptr, true).x +
        2 * ImGui::GetStyle().FramePadding.x;
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    // Keep the action against the right edge. If a narrow viewport or larger
    // text leaves no room beside Full leaderboard, give it its own row.
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + pilot_width <=
        ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
        ImGui::SameLine(right - pilot_width);
    else ImGui::SetCursorPosX(right - pilot_width);
    const bool open_pilot = linked ? button(pilot_label, false, {pilot_width, 0}) :
                                      terra_launcher::play_button(pilot_label, {pilot_width, 0});
    if (open_pilot) show_page(Page::Pilot);

    for (int i = 0; i < IM_ARRAYSIZE(board_edition_filters); ++i) {
        if (i) ImGui::SameLine();
        if (button(board_edition_labels[i], i == top_edition, {0, 0}) && i != top_edition) {
            top_edition = i;
            refresh_top_ten();
        }
    }
    share_scores_control(true);
    ImGui::Spacing();
    auto& mode = top_scoring_fixes[top_edition];
    if (scoring_control(mode, launcher_japanese)) refresh_top_ten();
    const char* standard_labels[] = {"Standard (Arcade 4 / Saturn 5)", "Standard (Arcade 4)", "Standard (Saturn 5)"};
    body_text(std::string(standard_labels[top_edition]) + ". Choose Full leaderboard for any level.", muted);
    if (top_edition == 1 && mode) body_text(tr("Different combinations of fixes rank separately.",
        "修正の組み合わせごとにランキングが分かれます。"), muted);
    auto& board = top_tens[top_edition * 2 + mode];
    if (board.request.valid() && board.request.wait_for(0ms) == std::future_status::ready) {
        try {
            board.scores = board.request.get();
        } catch (const std::exception& e) {
            board.error = e.what();
            if (board.scores) board.error += " Showing previous scores.";
        }
    }
    if (board.request.valid()) body_text("Loading scores…", muted);
    if (!board.error.empty()) body_text(board.error, error_color);
    if (board.scores) {
        const auto& scores = *board.scores;
        if (!scores.notice.empty()) body_text(scores.notice, muted);
        if (scores.runs.empty()) body_text("No scores yet.", muted);
        else if (ImGui::BeginTable("top-ten", 5, ImGuiTableFlags_BordersInnerH)) {
            ImGui::TableSetupColumn("Rank", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Pilot", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Stage", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Score", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("##replay", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Replay unavailable").x);
            ImGui::TableHeadersRow();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8, 2});
            for (const auto& run : scores.runs) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(run.place.c_str());
                ImGui::TableSetColumnIndex(1);
                ship_marker(run.ship);
                ImGui::TextUnformatted(run.pilot.c_str());
                std::string context = board_edition_name(run.edition);
                if (top_edition == 0 && !run.details.empty()) context += " · " + run.details;
                else if (const auto mode = displayed_scoring_mode(run); !mode.empty()) context += " · " + mode;
                body_text(context, muted);
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(run.stage ? std::to_string(run.stage).c_str() : "-");
                ImGui::TableSetColumnIndex(3);
                const float score_width = ImGui::CalcTextSize(run.score.c_str()).x;
                const float score_pad = ImGui::GetContentRegionAvail().x - score_width;
                if (score_pad > 0) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + score_pad);
                ImGui::TextUnformatted(run.score.c_str());
                ImGui::TableSetColumnIndex(4);
                if (run.unverified) ImGui::TextColored(accent, "Unverified");
                else {
                    ImGui::PushID(run.id.c_str());
                    online_run_controls(run);
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar();
            ImGui::EndTable();
        }
    }
    if (!board.request.valid() && (!board.error.empty() || (board.scores && board.scores->from_cache)) &&
        button("Retry", false, {0, 0})) refresh_top_ten();
    if (!feedback.empty()) body_text(feedback, accent);
    ImGui::EndDisabled();
}

void Wizard::request_board(unsigned number) {
    if (number != board_page) online_board.reset();
    board_page = number;
    board_error.clear();
    board_request = std::async(std::launch::async, fetch_replay_board, number, files.home, board_edition_filters[board_edition], settings[board_settings],
                               difficulty_for_request(board_difficulty, board_edition),
                               scoring_fixes_keys[board_scoring_fixes[board_edition]], -1);
}

void Wizard::online_run_controls(const OnlineRun& run) {
    if (run.id.empty()) { body_text("Replay unavailable", muted); return; }
    if (!button("View Replay", true, {0, 0})) return;
    const auto path = online_replay_path(run, files.home);
    const bool saved = std::find(replay_library.begin(), replay_library.end(), path) != replay_library.end();
    error_message.clear();
    feedback = saved ? "Opening replay…" : "Downloading " + run.title() + "…";
    replay_transfer = std::async(std::launch::async, save_online_run, run, files.home);
}

void Wizard::online_replays_page() {
    using namespace std::chrono_literals;
    if (board_request.valid() && board_request.wait_for(0ms) == std::future_status::ready) {
        try {
            online_board = board_request.get();
        } catch (const std::exception& e) {
            board_error = e.what();
            if (online_board) board_error += " Showing previous scores.";
        }
    }

    ImGui::BeginDisabled(replay_transfer.valid());
    if (button(return_page == Page::Leaderboards ? "Back to Top 10" : "Replay library", false, {0, 0}))
        show_page(return_page);
    ImGui::SameLine();
    ImGui::BeginDisabled(board_request.valid());
    if (button("Refresh scores", false, {0, 0})) request_board(board_page);
    ImGui::EndDisabled();
    ImGui::Spacing();

    auto row = [&](const OnlineRun& run, const std::string& heading) {
        ImGui::PushID(run.id.c_str());
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ship_marker(run.ship);
        body_text(heading);
        body_text(std::string(board_edition_name(run.edition)) + " · " + run.details, muted);
        ImGui::TableSetColumnIndex(1);
        if (run.unverified) body_text("Unverified", accent);
        else online_run_controls(run);
        ImGui::PopID();
    };
    auto table = [](const char* id) {
        if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_BordersInnerH)) return false;
        ImGui::TableSetupColumn("Run", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Replay", ImGuiTableColumnFlags_WidthFixed,
            ImGui::CalcTextSize("Replay unavailable").x + 2 * ImGui::GetStyle().FramePadding.x);
        return true;
    };

    if (table("sample")) {
        row(sample_run, "Sample replay · Stage 1");
        ImGui::EndTable();
    }
    if (!feedback.empty()) body_text(feedback, accent);
    ImGui::Spacing();
    body_text("Single-credit high scores");
    ImGui::BeginDisabled(board_request.valid());
    const int prior_edition = board_edition;
    const bool edition_changed = ImGui::Combo("Edition", &board_edition, board_edition_labels, IM_ARRAYSIZE(board_edition_labels));
    if (edition_changed) board_difficulty = transfer_difficulty_choice(board_difficulty, prior_edition, board_edition);
    if (!board_edition) body_text("Edition rules and difficulty differ.", muted);
    auto& mode = board_scoring_fixes[board_edition];
    const bool fixes_changed = scoring_control(mode, launcher_japanese);
    const bool enhanced_filters = board_edition == 1 && mode == 1;
    if (!enhanced_filters && board_settings >= 6) board_settings = 0;
    static constexpr const char* settings_labels[] = {"All settings", "Slowdown on", "Slowdown off",
        "Original roster and timing", "Four-ship roster", "Reduced lag", "Bonus step fix", "Bonus cap", "Extended bomb stock"};
    const bool settings_changed = ImGui::Combo("Settings", &board_settings, settings_labels,
                                               enhanced_filters ? IM_ARRAYSIZE(settings_labels) : 6);
    const char* levels[] = {"Any difficulty", "1", "2", "3", "4", "5", "6", "7", "8"};
    const bool level_changed = board_edition ?
        ImGui::Combo("Difficulty", &board_difficulty, levels, IM_ARRAYSIZE(levels)) :
        ImGui::Combo("Difficulty", &board_difficulty, combined_difficulties, IM_ARRAYSIZE(combined_difficulties));
    if (edition_changed || settings_changed || level_changed || fixes_changed) {
        online_board.reset();
        request_board(1);
    }
    ImGui::EndDisabled();
    if (board_request.valid()) body_text("Loading scores…", muted);
    if (!board_error.empty()) body_text(board_error, error_color);
    if (online_board) {
        if (!online_board->notice.empty()) body_text(online_board->notice, muted);
        if (online_board->runs.empty()) body_text("No scores on this page yet.", muted);
        else if (table("rankings")) {
            for (const auto& run : online_board->runs)
                row(run, run.place + ". " + run.pilot + "   Stage " +
                    (run.stage ? std::to_string(run.stage) : "-") + "   " + run.score + " pts");
            ImGui::EndTable();
        }
    }
    ImGui::BeginDisabled(board_request.valid());
    // Apply navigation after drawing both buttons. request_board can replace online_board.
    unsigned next = board_page;
    if (board_page > 1 && button("Previous page", false, {0, 0})) --next;
    if (online_board && online_board->more) {
        if (board_page > 1) ImGui::SameLine();
        if (button("Next page", false, {0, 0})) ++next;
    }
    if (next != board_page) {
        request_board(next);
        ImGui::SetScrollY(0);
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
}
} // namespace setup
